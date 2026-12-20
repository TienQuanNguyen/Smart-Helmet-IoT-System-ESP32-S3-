#include "system_state.h"

#include "esp_log.h"

static const char *TAG = "system_state";

static system_state_t s_state = SYSTEM_STATE_BOOT;

static bool s_manual_sos;
static bool s_waiting_for_imu_rearm;

bool system_state_init(void) {
  s_manual_sos = false;
  s_waiting_for_imu_rearm = false;
  s_state = SYSTEM_STATE_BOOT;
  ESP_LOGI(TAG, "Initial state: %s", system_state_to_string(s_state));
  system_state_set(SYSTEM_STATE_STARTUP_ALCOHOL_CHECK);
  return true;
}

system_state_t system_state_get(void) {
  return s_manual_sos ? SYSTEM_STATE_EMERGENCY_REPORTING : s_state;
}

bool system_state_manual_sos(void) { return s_manual_sos; }

bool system_state_accident_active(void) {
  return s_state == SYSTEM_STATE_ACCIDENT_DETECTED ||
         s_state == SYSTEM_STATE_EMERGENCY_REPORTING;
}

void system_state_set(system_state_t new_state) {
  if (new_state == s_state) {
    return;
  }

  ESP_LOGI(TAG, "State transition: %s -> %s", system_state_to_string(s_state),
           system_state_to_string(new_state));
  s_state = new_state;
}

void system_state_handle_event(system_event_t event) {
  if (event == SYSTEM_EVENT_IMU_REARMED) {
    s_waiting_for_imu_rearm = false;
    return;
  }
  if (system_state_accident_active() &&
      (event == SYSTEM_EVENT_SOS_PRESSED || event == SYSTEM_EVENT_SOS_CANCELLED)) {
    s_manual_sos = false;
    s_waiting_for_imu_rearm = true;
    system_state_set(SYSTEM_STATE_DRIVING_MONITORING);
    return;
  }
  if (event == SYSTEM_EVENT_SOS_PRESSED) {
    s_manual_sos = true;
    return;
  }
  if (event == SYSTEM_EVENT_SOS_CANCELLED) {
    s_manual_sos = false;
    return;
  }

  /* Battery warnings are orthogonal to ride authorization and safety.
   * Let the current FSM progress; never park accident monitoring on low SOC. */
  if (event == SYSTEM_EVENT_BATTERY_LOW ||
      event == SYSTEM_EVENT_BATTERY_CRITICAL ||
      event == SYSTEM_EVENT_BATTERY_RECOVERED) {
    ESP_LOGW(TAG, "Battery advisory: %s", system_event_to_string(event));
  }

  switch (s_state) {
    case SYSTEM_STATE_STARTUP_ALCOHOL_CHECK:
      if (event == SYSTEM_EVENT_ALCOHOL_PASS) {
        system_state_set(SYSTEM_STATE_READY_TO_RIDE);
      } else if (event == SYSTEM_EVENT_ALCOHOL_FAIL) {
        system_state_set(SYSTEM_STATE_LOW_POWER_IDLE);
      }
      break;

    case SYSTEM_STATE_READY_TO_RIDE:
      if (event == SYSTEM_EVENT_NONE) {
        system_state_set(SYSTEM_STATE_DRIVING_MONITORING);
      }
      break;

    case SYSTEM_STATE_DRIVING_MONITORING:
      if (!s_waiting_for_imu_rearm &&
          (event == SYSTEM_EVENT_FALL_CONFIRMED ||
           (!HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY && event == SYSTEM_EVENT_IMU_IMPACT))) {
        system_state_set(SYSTEM_STATE_ACCIDENT_DETECTED);
      }
      break;

    case SYSTEM_STATE_ACCIDENT_DETECTED:
      system_state_set(SYSTEM_STATE_EMERGENCY_REPORTING);
      break;

    default:
      break;
  }
}

const char *system_state_to_string(system_state_t state) {
  switch (state) {
    case SYSTEM_STATE_BOOT:
      return "BOOT";
    case SYSTEM_STATE_STARTUP_ALCOHOL_CHECK:
      return "STARTUP_ALCOHOL_CHECK";
    case SYSTEM_STATE_READY_TO_RIDE:
      return "READY_TO_RIDE";
    case SYSTEM_STATE_DRIVING_MONITORING:
      return "DRIVING_MONITORING";
    case SYSTEM_STATE_ACCIDENT_DETECTED:
      return "ACCIDENT_DETECTED";
    case SYSTEM_STATE_EMERGENCY_REPORTING:
      return "EMERGENCY_REPORTING";
    case SYSTEM_STATE_LOW_POWER_IDLE:
      return "LOW_POWER_IDLE";
    default:
      return "UNKNOWN_STATE";
  }
}

const char *system_event_to_string(system_event_t event) {
  switch (event) {
    case SYSTEM_EVENT_NONE:
      return "NONE";
    case SYSTEM_EVENT_ALCOHOL_PASS:
      return "ALCOHOL_PASS";
    case SYSTEM_EVENT_ALCOHOL_FAIL:
      return "ALCOHOL_FAIL";
    case SYSTEM_EVENT_IMU_IMPACT:
      return "IMU_IMPACT";
    case SYSTEM_EVENT_FALL_CONFIRMED:
      return "FALL_CONFIRMED";
    case SYSTEM_EVENT_GPS_VALID:
      return "GPS_VALID";
    case SYSTEM_EVENT_WIFI_CONNECTED:
      return "WIFI_CONNECTED";
    case SYSTEM_EVENT_WIFI_LOST:
      return "WIFI_LOST";
    case SYSTEM_EVENT_BLE_CONNECTED:
      return "BLE_CONNECTED";
    case SYSTEM_EVENT_BLE_LOST:
      return "BLE_LOST";
    case SYSTEM_EVENT_SOS_PRESSED:
      return "SOS_PRESSED";
    case SYSTEM_EVENT_SOS_CANCELLED:
      return "SOS_CANCELLED";
    case SYSTEM_EVENT_IMU_REARMED:
      return "IMU_REARMED";
    case SYSTEM_EVENT_ACCIDENT_CANCELLED:
      return "ACCIDENT_CANCELLED";
    case SYSTEM_EVENT_BATTERY_LOW:
      return "BATTERY_LOW";
    case SYSTEM_EVENT_BATTERY_CRITICAL:
      return "BATTERY_CRITICAL";
    case SYSTEM_EVENT_BATTERY_RECOVERED:
      return "BATTERY_RECOVERED";
    default:
      return "UNKNOWN_EVENT";
  }
}
