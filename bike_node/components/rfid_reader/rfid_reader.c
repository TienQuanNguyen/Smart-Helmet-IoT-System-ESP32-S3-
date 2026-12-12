#include "rfid_reader.h"

#include <string.h>
#include "driver/spi_master.h"
#include "rc522_driver_internal.h"
#include "freertos/FreeRTOS.h"
#include "rc522.h"
#include "rc522_picc.h"
#include "rc522_pcd_internal.h"

#include "esp_check.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

static const char *TAG = "rfid_reader";

static bool s_initialized, s_attempted, s_present;
static esp_err_t s_init_error = ESP_ERR_INVALID_STATE;
static rc522_driver_handle_t s_driver;
static rc522_handle_t s_scanner;
static rfid_reader_uid_t s_uid;
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

/* The MFRC522 samples a register address followed by a data byte while CS
 * stays low. Repeating the address is valid for FIFO reads and writes. */
static esp_err_t transfer_register(rc522_driver_handle_t driver, uint8_t header,
                                   const uint8_t *tx, uint8_t *rx, size_t length) {
  spi_transaction_t t = {.length = 16,
                         .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA};
  const rfid_reader_config_t *cfg = driver->config;
  t.tx_data[0] = header;
  for (size_t i = 0; i < length; ++i) {
    t.tx_data[1] = tx ? tx[i] : 0;
    ESP_RETURN_ON_ERROR(gpio_set_level(cfg->cs_gpio, 0), TAG, "CS select failed");
    esp_rom_delay_us(5);
    esp_err_t err = spi_device_polling_transmit(driver->device, &t);
    esp_rom_delay_us(5);
    ESP_RETURN_ON_ERROR(gpio_set_level(cfg->cs_gpio, 1), TAG, "CS release failed");
    esp_rom_delay_us(5);
    if (err != ESP_OK) return err;
    if (rx) rx[i] = t.rx_data[1];
  }
  return ESP_OK;
}

static esp_err_t write_register(rc522_driver_handle_t driver, uint8_t address,
                                const rc522_bytes_t *bytes) {
  return transfer_register(driver, address << 1, bytes->ptr, NULL, bytes->length);
}

static esp_err_t read_register(rc522_driver_handle_t driver, uint8_t address,
                               rc522_bytes_t *bytes) {
  return transfer_register(driver, (address << 1) | 0x80, NULL, bytes->ptr, bytes->length);
}

static esp_err_t reset_reader(rc522_driver_handle_t driver) {
  const rfid_reader_config_t *cfg = driver->config;
  ESP_RETURN_ON_ERROR(gpio_set_level(cfg->rst_gpio, 0), TAG, "RST low failed");
  vTaskDelay(pdMS_TO_TICKS(20));
  ESP_RETURN_ON_ERROR(gpio_set_level(cfg->rst_gpio, 1), TAG, "RST high failed");
  vTaskDelay(pdMS_TO_TICKS(50));
  return ESP_OK;
}

static esp_err_t install_transport(rc522_driver_handle_t driver) {
  const rfid_reader_config_t *cfg = driver->config;
  spi_bus_config_t bus = {.sclk_io_num = cfg->sck_gpio, .mosi_io_num = cfg->mosi_gpio,
                          .miso_io_num = cfg->miso_gpio, .quadwp_io_num = -1, .quadhd_io_num = -1};
  spi_device_interface_config_t dev = {.clock_speed_hz = cfg->clock_speed_hz,
                                       .mode = 0, .spics_io_num = -1, .queue_size = 1};
  /* Keep the reader deselected throughout reset, including bus setup. */
  gpio_config_t cs = {.pin_bit_mask = 1ULL << cfg->cs_gpio, .mode = GPIO_MODE_OUTPUT};
  ESP_RETURN_ON_ERROR(gpio_set_level(cfg->cs_gpio, 1), TAG, "CS idle failed");
  ESP_RETURN_ON_ERROR(gpio_config(&cs), TAG, "CS setup failed");
  ESP_RETURN_ON_ERROR(rc522_driver_init_rst_pin(cfg->rst_gpio), TAG, "RST setup failed");
  ESP_RETURN_ON_ERROR(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED), TAG, "SPI setup failed");
  spi_device_handle_t device = NULL;
  esp_err_t err = spi_bus_add_device(SPI2_HOST, &dev, &device);
  if (err == ESP_OK) driver->device = device;
  else spi_bus_free(SPI2_HOST);
  return err;
}

static esp_err_t uninstall_transport(rc522_driver_handle_t driver) {
  ESP_RETURN_ON_ERROR(spi_bus_remove_device(driver->device), TAG, "SPI remove failed");
  driver->device = NULL;
  return spi_bus_free(SPI2_HOST);
}

/* Compare the same read with opposite weak input bias. A responding
 * reader should drive MISO strongly enough to give the same version. */
static void diagnose_miso(const rfid_reader_config_t *cfg) {
  uint8_t down = 0, up = 0;
  esp_err_t err = gpio_set_pull_mode(cfg->miso_gpio, GPIO_PULLDOWN_ONLY);
  if (err == ESP_OK) {
    vTaskDelay(pdMS_TO_TICKS(20));
    err = rc522_pcd_read(s_scanner, RC522_PCD_VERSION_REG, &down);
  }
  if (err == ESP_OK) err = gpio_set_pull_mode(cfg->miso_gpio, GPIO_PULLUP_ONLY);
  if (err == ESP_OK) {
    vTaskDelay(pdMS_TO_TICKS(20));
    err = rc522_pcd_read(s_scanner, RC522_PCD_VERSION_REG, &up);
  }
  gpio_set_pull_mode(cfg->miso_gpio, GPIO_FLOATING);
  if (err == ESP_OK)
    ESP_LOGW(TAG, "MISO GPIO%d VersionReg: pulldown=0x%02X pullup=0x%02X",
             cfg->miso_gpio, down, up);
}

static esp_err_t check_reader_bus(void) {
  ESP_RETURN_ON_ERROR(rc522_pcd_reset(s_scanner, 150), TAG, "RC522 reset failed");
  uint8_t first = 0;
  for (unsigned i = 0; i < 8; ++i) {
    uint8_t version = 0;
    ESP_RETURN_ON_ERROR(rc522_pcd_read(s_scanner, RC522_PCD_VERSION_REG, &version),
                        TAG, "VersionReg read failed");
    if (i == 0) first = version;
    ESP_RETURN_ON_FALSE(version != 0 && version != 0xff && version == first,
                        ESP_FAIL, TAG, "SPI sample %u: VersionReg=0x%02X first=0x%02X",
                        i + 1, version, first);
    ESP_RETURN_ON_ERROR(rc522_pcd_rw_test(s_scanner), TAG,
                        "SPI sample %u: FIFO failed, VersionReg=0x%02X", i + 1, version);
  }
  ESP_LOGI(TAG, "SPI check 8/8: VersionReg=0x%02X, FIFO OK", first);
  return ESP_OK;
}

static void card_changed(void *arg, esp_event_base_t base, int32_t id,
                         void *data) {
  (void)arg;
  (void)base;
  (void)id;
  const rc522_picc_state_changed_event_t *event = data;
  const rc522_picc_t *picc = event->picc;
  bool present = picc->state == RC522_PICC_STATE_ACTIVE ||
                 picc->state == RC522_PICC_STATE_ACTIVE_H;
  size_t length = picc->uid.length;
  present = present && (length == 4 || length == 7 || length == 10);
  portENTER_CRITICAL(&s_lock);
  memset(&s_uid, 0, sizeof(s_uid));
  s_present = present;
  if (present) {
    s_uid.length = length;
    memcpy(s_uid.bytes, picc->uid.value, length);
  }
  portEXIT_CRITICAL(&s_lock);
  if (!present && (event->old_state == RC522_PICC_STATE_ACTIVE ||
             event->old_state == RC522_PICC_STATE_ACTIVE_H)) {
    ESP_LOGI(TAG, "Card removed or communication lost");
  }
}

esp_err_t rfid_reader_init(const rfid_reader_config_t *config) {
  ESP_RETURN_ON_FALSE(config != NULL, ESP_ERR_INVALID_ARG, TAG,
                      "RFID config is NULL");
  ESP_RETURN_ON_FALSE(config->clock_speed_hz > 0 &&
                          config->clock_speed_hz <= 10000000,
                      ESP_ERR_INVALID_ARG, TAG, "Invalid SPI clock");
  ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(config->cs_gpio) &&
                          GPIO_IS_VALID_OUTPUT_GPIO(config->sck_gpio) &&
                          GPIO_IS_VALID_GPIO(config->miso_gpio) &&
                          GPIO_IS_VALID_OUTPUT_GPIO(config->mosi_gpio) &&
                          GPIO_IS_VALID_OUTPUT_GPIO(config->rst_gpio),
                      ESP_ERR_INVALID_ARG, TAG, "Invalid RFID pins");
  int pins[] = {config->cs_gpio, config->sck_gpio, config->miso_gpio,
                config->mosi_gpio, config->rst_gpio};
  for (unsigned i = 0; i < 5; ++i)
    for (unsigned j = i + 1; j < 5; ++j)
      ESP_RETURN_ON_FALSE(pins[i] != pins[j], ESP_ERR_INVALID_ARG, TAG,
                          "RFID pins overlap");
  if (s_initialized) return ESP_OK;
  /* Failed initialization is terminal until reboot; avoid duplicate tasks. */
  if (s_attempted) return s_init_error;
  s_attempted = true;
  s_init_error = rc522_driver_create(config, sizeof(*config), &s_driver);
  if (s_init_error != ESP_OK) return s_init_error;
  s_driver->install = install_transport;
  s_driver->uninstall = uninstall_transport;
  s_driver->reset = reset_reader;
  s_driver->send = write_register;
  s_driver->receive = read_register;
  s_init_error = rc522_driver_install(s_driver);
  if (s_init_error != ESP_OK) {
    rc522_driver_destroy(s_driver);
    s_driver = NULL;
    return s_init_error;
  }
  rc522_config_t scanner = {.driver = s_driver, .poll_interval_ms = 100};
  s_init_error = rc522_create(&scanner, &s_scanner);
  if (s_init_error == ESP_OK) {
    s_init_error = check_reader_bus();
    if (s_init_error != ESP_OK) {
      ESP_LOGW(TAG, "Retrying SPI check after reset");
      s_init_error = check_reader_bus();
    }
    if (s_init_error != ESP_OK) diagnose_miso(config);
  }
  if (s_init_error == ESP_OK)
    s_init_error = rc522_register_events(s_scanner, RC522_EVENT_PICC_STATE_CHANGED,
                                         card_changed, NULL);
  if (s_init_error == ESP_OK) {
    /* start() resets the chip again after the probe and leaves the
     * scanner idle if its FIFO or version check fails. */
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
      s_init_error = rc522_start(s_scanner);
      if (s_init_error == ESP_OK || attempt == 3) break;
      ESP_LOGW(TAG, "Reader start failed on attempt %u, retrying", attempt);
      vTaskDelay(pdMS_TO_TICKS(100));
    }
  }
  if (s_init_error != ESP_OK) {
    if (s_scanner) {
      rc522_destroy(s_scanner);
      s_scanner = NULL;
    }
    rc522_driver_uninstall(s_driver);
    rc522_driver_destroy(s_driver);
    s_driver = NULL;
    ESP_LOGE(TAG, "RC522 init failed: %s", esp_err_to_name(s_init_error));
    return s_init_error;
  }
  s_initialized = true;
  ESP_LOGI(TAG, "RC522 SPI ready; waiting for a card");
  return ESP_OK;
}

bool rfid_reader_is_initialized(void) {
  return s_initialized;
}

esp_err_t rfid_reader_poll_uid(rfid_reader_uid_t *uid, bool *card_present) {
  ESP_RETURN_ON_FALSE(uid != NULL, ESP_ERR_INVALID_ARG, TAG, "UID is NULL");
  ESP_RETURN_ON_FALSE(card_present != NULL, ESP_ERR_INVALID_ARG, TAG,
                      "card_present is NULL");
  memset(uid, 0, sizeof(*uid));
  *card_present = false;
  ESP_RETURN_ON_FALSE(s_initialized, ESP_ERR_INVALID_STATE, TAG,
                      "RFID reader is not initialized");

  portENTER_CRITICAL(&s_lock);
  *uid = s_uid;
  *card_present = s_present;
  portEXIT_CRITICAL(&s_lock);
  return ESP_OK;
}
