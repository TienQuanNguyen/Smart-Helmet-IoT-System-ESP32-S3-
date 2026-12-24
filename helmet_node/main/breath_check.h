#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  // Return a fresh forward flow reading, or false on stale data or sensor error.
  bool (*read_ml_s)(uint32_t *flow);
  uint32_t min_ml_s;
  uint32_t max_ml_s;
  uint32_t min_duration_ms;
  uint32_t min_volume_ml;
} breath_sensor_t;

typedef enum {
  BREATH_NO_VALID_SAMPLE,
  BREATH_SENSOR_ERROR,
  BREATH_VALID
} breath_result_t;

bool breath_sensor_ready(const breath_sensor_t *sensor);
breath_result_t breath_wait(const breath_sensor_t *sensor,
                            uint32_t (*now_ms)(void), void (*poll_delay)(void));
