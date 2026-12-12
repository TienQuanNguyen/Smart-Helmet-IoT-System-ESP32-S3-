#pragma once

#include <stdbool.h>
#include "esp_err.h"

esp_err_t bike_oled_init(void);
/* Each row is supplied as a string literal, retained for redraw detection. */
void bike_oled_show(const char *lock, const char *mq3, const char *ble,
                    const char *notice);
