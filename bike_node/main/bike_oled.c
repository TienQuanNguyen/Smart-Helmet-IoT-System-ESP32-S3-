#include "bike_oled.h"

#include <stdint.h>
#include <string.h>
#include "bike_config.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "sdkconfig.h"

#if CONFIG_BIKE_OLED_SSD1306_32
#define BIKE_OLED_HEIGHT 32
#else
#define BIKE_OLED_HEIGHT 64
#endif
#if CONFIG_BIKE_OLED_SH1106_64
#define BIKE_OLED_COL_OFFSET 2
#else
#define BIKE_OLED_COL_OFFSET 0
#endif

static const char *TAG = "bike_oled";
static i2c_master_bus_handle_t bus;
static i2c_master_dev_handle_t display;
static const char *last_rows[4];

/* Five columns per capital letter. Bit zero is the top pixel. */
static const uint8_t letters[26][5] = {
    {126,17,17,17,126}, {127,73,73,73,54}, {62,65,65,65,34},
    {127,65,65,34,28}, {127,73,73,73,65}, {127,9,9,9,1},
    {62,65,73,73,122}, {127,8,8,8,127}, {0,65,127,65,0},
    {32,64,65,63,1}, {127,8,20,34,65}, {127,64,64,64,64},
    {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62},
    {127,9,9,9,6}, {62,65,81,33,94}, {127,9,25,41,70},
    {38,73,73,73,50}, {1,1,127,1,1}, {63,64,64,64,63},
    {31,32,64,32,31}, {127,32,24,32,127}, {99,20,8,20,99},
    {3,4,120,4,3}, {97,81,73,69,67}
};
static const uint8_t three[5] = {34,65,73,73,54};
/* 13x13 globe with a one-pixel margin above and to its right. */
static const uint8_t globe[2][13] = {
    {0xc0, 0xb0, 0xa8, 0xe4, 0x9c, 0xa2, 0xa6, 0xa2, 0x9c, 0xe4, 0xa8, 0xb0, 0xc0},
    {0x01, 0x06, 0x0a, 0x13, 0x1c, 0x22, 0x32, 0x22, 0x1c, 0x13, 0x0a, 0x06, 0x01}
};

static esp_err_t send_page(unsigned page, const uint8_t pixels[129]) {
  const uint8_t pos[] = {0x00, 0xb0 | page, BIKE_OLED_COL_OFFSET, 0x10};
  esp_err_t err = i2c_master_transmit(display, pos, sizeof(pos), 30);
  return err == ESP_OK ? i2c_master_transmit(display, pixels, 129, 30) : err;
}

/* One page is eight pixels high. The lock and MQ3 rows use two pages
 * each on 64-pixel panels. All four rows fit at normal size on 128x32. */
static esp_err_t draw_row(unsigned page, const char *text, unsigned scale) {
  const size_t width = strlen(text) * 6 * scale;
  if (width > 128) return ESP_ERR_INVALID_SIZE;
  for (unsigned half = 0; half < scale; ++half) {
    uint8_t pixels[129] = {0x40};
    size_t x = 1 + (128 - width) / 2;
    for (const char *c = text; *c; ++c, x += 6 * scale) {
      const uint8_t *glyph = *c == '3' ? three :
          (*c >= 'A' && *c <= 'Z' ? letters[*c - 'A'] : NULL);
      if (!glyph) continue;
      for (unsigned j = 0; j < 5; ++j) {
        if (scale == 1) {
          pixels[x + j] = glyph[j];
        } else {
          uint8_t bits = glyph[j] >> (half * 4);
          uint8_t doubled = 0;
          for (unsigned k = 0; k < 4; ++k)
            if (bits & (1u << k)) doubled |= 3u << (2 * k);
          pixels[x + 2*j] = pixels[x + 2*j + 1] = doubled;
        }
      }
    }
    if (page + half < 2) {
      /* pixels[0] is the I2C control byte. Leave one blank column at right. */
      memcpy(pixels + sizeof(pixels) - sizeof(globe[0]) - 1,
             globe[page + half], sizeof(globe[0]));
    }
    esp_err_t err = send_page(page + half, pixels);
    if (err != ESP_OK) return err;
  }
  return ESP_OK;
}

static void close_display(void) {
  if (display) i2c_master_bus_rm_device(display);
  if (bus) i2c_del_master_bus(bus);
  display = NULL;
  bus = NULL;
  memset(last_rows, 0, sizeof(last_rows));
}

esp_err_t bike_oled_init(void) {
  const i2c_master_bus_config_t cfg = {.i2c_port = I2C_NUM_0,
      .sda_io_num = BIKE_OLED_SDA_GPIO, .scl_io_num = BIKE_OLED_SCL_GPIO,
      .clk_source = I2C_CLK_SRC_DEFAULT, .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true};
  const i2c_device_config_t dev = {.dev_addr_length = I2C_ADDR_BIT_LEN_7,
      .device_address = BIKE_OLED_ADDR, .scl_speed_hz = 100000};
  esp_err_t err = i2c_new_master_bus(&cfg, &bus);
  if (err != ESP_OK) return err;
  err = i2c_master_probe(bus, BIKE_OLED_ADDR, 30);
  if (err == ESP_OK) err = i2c_master_bus_add_device(bus, &dev, &display);
  const uint8_t init[] = {0, 0xae, 0xd5, 0x80, 0xa8, BIKE_OLED_HEIGHT-1,
      0xd3, 0, 0x40,
#if CONFIG_BIKE_OLED_SH1106_64
      0xad, 0x8b,             /* SH1106 DC-DC on */
#else
      0x8d, 0x14, 0x20, 2,   /* SSD1306 charge pump on, page addressing */
#endif
      0xa1, 0xc8, 0xda, BIKE_OLED_HEIGHT == 32 ? 0x02 : 0x12,
      0x81, 0x7f, 0xa4, 0xa6};
  if (err == ESP_OK) err = i2c_master_transmit(display, init, sizeof(init), 30);
  const uint8_t blank[129] = {0x40};
  for (unsigned page = 0; err == ESP_OK && page < BIKE_OLED_HEIGHT / 8; ++page)
    err = send_page(page, blank);
  const uint8_t on[] = {0, 0xaf};
  if (err == ESP_OK) err = i2c_master_transmit(display, on, sizeof(on), 30);
  if (err != ESP_OK) close_display();
  return err;
}

void bike_oled_show(const char *lock, const char *mq3, const char *ble,
                    const char *notice) {
  if (!display) return;
  static const unsigned tall_pages[] = {0, 2, 5, 7};
  const char *rows[] = {lock, mq3, ble, notice};
  for (unsigned i = 0; i < 4; ++i) {
    if (last_rows[i] && strcmp(last_rows[i], rows[i]) == 0) continue;
    const unsigned page = BIKE_OLED_HEIGHT == 64 ? tall_pages[i] : i;
    const unsigned scale = BIKE_OLED_HEIGHT == 64 && i < 2 ? 2 : 1;
    esp_err_t err = draw_row(page, rows[i], scale);
    if (err != ESP_OK) {
      ESP_LOGW(TAG, "OLED write failed: %s", esp_err_to_name(err));
      close_display();
      return;
    }
    last_rows[i] = rows[i];
  }
}
