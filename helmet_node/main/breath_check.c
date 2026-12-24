#include "breath_check.h"

#define BREATH_TIMEOUT_MS 15000U
#define MAX_SAMPLE_GAP_MS 100U
#define IDLE_MS 300U

bool breath_sensor_ready(const breath_sensor_t *sensor) {
  return sensor && sensor->read_ml_s && sensor->min_ml_s > 0 &&
         sensor->max_ml_s >= sensor->min_ml_s && sensor->min_volume_ml > 0 &&
         sensor->min_duration_ms > 0 &&
         sensor->min_duration_ms < BREATH_TIMEOUT_MS - IDLE_MS;
}

breath_result_t breath_wait(const breath_sensor_t *sensor,
                            uint32_t (*now_ms)(void), void (*poll_delay)(void)) {
  if (!breath_sensor_ready(sensor))
    return BREATH_SENSOR_ERROR;

  uint32_t start = now_ms();
  uint32_t previous = start;
  uint32_t idle_ms = 0, blowing_ms = 0;
  uint64_t volume_ul = 0;
  bool was_idle = false, blowing = false;
  while (true) {
    uint32_t flow = 0;
    if (!sensor->read_ml_s(&flow))
      return BREATH_SENSOR_ERROR;
    uint32_t now = now_ms();
    uint32_t dt = now - previous;
    previous = now;
    if (now - start >= BREATH_TIMEOUT_MS)
      return BREATH_NO_VALID_SAMPLE;
    if (dt > MAX_SAMPLE_GAP_MS || flow > sensor->max_ml_s)
      return BREATH_SENSOR_ERROR;

    // Require a quiet baseline before the rising edge, even on a retry.
    if (flow < sensor->min_ml_s) {
      if (blowing)
        return BREATH_NO_VALID_SAMPLE;
      if (was_idle)
        idle_ms += dt;
      was_idle = true;
    } else if (blowing) {
      blowing_ms += dt;
      volume_ul += (uint64_t)flow * dt;
      if (blowing_ms >= sensor->min_duration_ms &&
          volume_ul >= (uint64_t)sensor->min_volume_ml * 1000U)
        return BREATH_VALID;
    } else {
      blowing = idle_ms >= IDLE_MS;
      idle_ms = 0;
      was_idle = false;
    }
    poll_delay();
  }
}
