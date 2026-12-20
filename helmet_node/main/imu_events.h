#pragma once

#include "accident_detector.h"
#include "esp_log.h"
#include "system_config.h"
#include "system_state.h"

typedef struct {
  bool impact_event_sent;
  bool fall_event_sent;
} imu_events_t;

/* Called only by the IMU task. Return true when the rearm marker is queued. */
static inline bool imu_publish_events(imu_events_t *events,
                                      const accident_result_t *result,
                                      bool rearm_requested) {
  if (rearm_requested) {
    /* FIFO orders this marker after any samples queued before Cancel. */
    if (accident_detector_get_status() == ACCIDENT_STATUS_NORMAL &&
        event_manager_publish(SYSTEM_EVENT_IMU_REARMED)) {
      *events = (imu_events_t){0};
      return true;
    }
    return false;
  }

  if (HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY && !result->impact_detected)
    events->impact_event_sent = false;
  if (result->impact_detected && !events->impact_event_sent) {
    ESP_LOGW(SYSTEM_NAME, "IMU impact: %.2fg tilt=%.1fdeg",
             result->accel_magnitude_g, result->tilt_angle_deg);
    events->impact_event_sent = event_manager_publish(SYSTEM_EVENT_IMU_IMPACT);
  }
  if (result->fall_confirmed && !events->fall_event_sent) {
    ESP_LOGW(SYSTEM_NAME, "Fall confirmed: %.2fg tilt=%.1fdeg",
             result->accel_magnitude_g, result->tilt_angle_deg);
    events->fall_event_sent = event_manager_publish(SYSTEM_EVENT_FALL_CONFIRMED);
  }
  return false;
}
