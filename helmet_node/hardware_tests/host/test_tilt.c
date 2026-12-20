/* Synthetic vectors only. Deliver queued events synchronously to the real FSM. */
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

#include "imu_events.h"

#define CHECK(expr) do { if (!(expr)) { \
  fprintf(stderr, "FAIL line %d at %u ms: %s\n", __LINE__, now, #expr); \
  exit(1); \
} } while (0)

static imu_events_t events;
static unsigned impacts, falls, accidents, rearms;
static bool waiting;
static uint32_t now;

bool event_manager_publish(system_event_t event) {
  if (event == SYSTEM_EVENT_IMU_IMPACT) ++impacts;
  else if (event == SYSTEM_EVENT_FALL_CONFIRMED) ++falls;
  else if (event == SYSTEM_EVENT_IMU_REARMED) ++rearms;
  else CHECK(0);
  bool before = system_state_accident_active();
  system_state_handle_event(event);
  if (!before && system_state_accident_active()) ++accidents;
  return true;
}

static void start(void) {
  CHECK(accident_detector_init() && system_state_init());
  now = 87000;
  events = (imu_events_t){0};
  impacts = falls = accidents = rearms = 0;
  waiting = false;
  system_state_handle_event(SYSTEM_EVENT_ALCOHOL_PASS);
  system_state_handle_event(SYSTEM_EVENT_NONE);
  CHECK(system_state_get() == SYSTEM_STATE_DRIVING_MONITORING);
}

static accident_result_t sample(float degrees, float g) {
  double radians = degrees * 3.141592653589793 / 180.0;
  accident_result_t r;
  CHECK(accident_detector_update(g * sin(radians), 0, g * cos(radians), now, &r));
  CHECK(fabsf(r.accel_magnitude_g - g) < 1e-5f);
  CHECK(fabsf(r.tilt_angle_deg - degrees) < 2e-5f);
  if (imu_publish_events(&events, &r, waiting)) waiting = false;
  return r;
}

static void hold(float degrees, unsigned duration) {
  CHECK(duration % 20 == 0);
  for (unsigned i = 0; i <= duration; i += 20) {
    sample(degrees, 1);
    now += 20;
  }
}

static void test_pulses(void) {
  start();
  CHECK(!sample(0, 3).impact_detected);
  now += 20;
  CHECK(sample(0, 4.76f).impact_detected);
  CHECK(accidents == !HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY);
  now += 20;
  sample(0, 4.76f);
  CHECK(impacts == 1);
  now += 20;
  sample(0, 1);
  now += 20;
  sample(0, 4.11f);
  CHECK(impacts == 1 + HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY);
  now += 20;
  sample(0, 3);
  now += 20;
  sample(0, 4);
  CHECK(impacts == 1 + 2 * HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY);
  CHECK(!falls && accidents == !HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY);
  if (HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY)
    CHECK(system_state_get() == SYSTEM_STATE_DRIVING_MONITORING);
}

static void test_angles(void) {
  start();
  hold(85, 1000);
  hold(0, 0);
  hold(85, 1500);
  hold(50, 0);
  hold(85, 1500);
  CHECK(!falls && !accidents);
  start();
  hold(58, 3000);
  CHECK(falls == (FALL_TILT_THRESHOLD_DEG < 58) && accidents == falls);
  printf("58 deg / 3 s: %u FALL\n", falls);
  start();
  hold(FALL_TILT_THRESHOLD_DEG - 0.01f, 2100);
  CHECK(!falls);
  hold(FALL_TILT_THRESHOLD_DEG + 0.01f, 2100);
  CHECK(falls == 1);
  start();
  /* The computed float may round to either side of the nominal angle. */
  float actual = sample(FALL_TILT_THRESHOLD_DEG, 1).tilt_angle_deg;
  now += 20;
  hold(FALL_TILT_THRESHOLD_DEG, 2000);
  CHECK(falls == (actual > FALL_TILT_THRESHOLD_DEG));
  printf("nominal %.0f, computed %.8f: %u FALL\n",
         FALL_TILT_THRESHOLD_DEG, actual, falls);
  if (actual <= FALL_TILT_THRESHOLD_DEG) {
    start();
    hold(85, 1500);
    hold(FALL_TILT_THRESHOLD_DEG, 0);
    hold(85, 1500);
    CHECK(!falls);
  }
}

static void test_cancel(void) {
  start();
  hold(85, 1980);
  --now;
  CHECK(!sample(85, 1).fall_confirmed && !accidents);
  ++now;
  CHECK(sample(85, 1).fall_confirmed && accidents == 1);
  CHECK(system_state_get() == SYSTEM_STATE_ACCIDENT_DETECTED);
  now += 20;
  hold(85, 2300);
  CHECK(!impacts && falls == 1 && accidents == 1);
  system_state_handle_event(SYSTEM_EVENT_NONE);
  CHECK(system_state_get() == SYSTEM_STATE_EMERGENCY_REPORTING);
  system_state_handle_event(SYSTEM_EVENT_SOS_PRESSED);
  CHECK(!system_state_accident_active() && !system_state_manual_sos());
  waiting = true;
  system_state_handle_event(SYSTEM_EVENT_FALL_CONFIRMED);
  system_state_handle_event(SYSTEM_EVENT_IMU_IMPACT);
  hold(85, 2500);
  CHECK(waiting && !rearms && falls == 1 && !system_state_accident_active());
  hold(0, 20);
  CHECK(!waiting && rearms == 1);
  hold(85, 2000);
  CHECK(falls == 2 && accidents == 2);
}

/* Characterize the existing pre-drive latch without requiring it as policy. */
static void probe_startup_latch(void) {
  start();
  CHECK(system_state_init());
  hold(85, 2100);
  CHECK(!accidents && system_state_get() == SYSTEM_STATE_STARTUP_ALCOHOL_CHECK);
  hold(0, 200);
  system_state_handle_event(SYSTEM_EVENT_ALCOHOL_PASS);
  system_state_handle_event(SYSTEM_EVENT_NONE);
  CHECK(system_state_get() == SYSTEM_STATE_DRIVING_MONITORING);
  hold(85, 2100);
  CHECK(accident_detector_get_status() == ACCIDENT_STATUS_FALL_CONFIRMED);
  printf("Startup tilt, upright, new driving tilt: %u driving alerts\n", accidents);
}

int main(void) {
  probe_startup_latch();
  test_pulses();
  test_angles();
  test_cancel();
  start();
  hold(85, 980);
  sample(85, 4.76f);
  now += 20;
  hold(85, 940);
  CHECK(now == 87000 + 1980);
  CHECK(!falls && accidents == !HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY);
  sample(85, 4.11f);
  CHECK(!falls);
  now += 20;
  CHECK(now == 87000 + 2000);
  CHECK(sample(85, 4.11f).fall_confirmed && falls == 1 && accidents == 1);
  CHECK(system_state_init());
  system_state_t outside[] = {SYSTEM_STATE_STARTUP_ALCOHOL_CHECK,
                              SYSTEM_STATE_READY_TO_RIDE, SYSTEM_STATE_LOW_POWER_IDLE};
  for (unsigned i = 0; i < sizeof(outside)/sizeof(outside[0]); ++i) {
    system_state_set(outside[i]);
    system_state_handle_event(SYSTEM_EVENT_IMU_IMPACT);
    system_state_handle_event(SYSTEM_EVENT_FALL_CONFIRMED);
    CHECK(system_state_get() == outside[i] && !system_state_accident_active());
  }
  start();
  system_state_handle_event(SYSTEM_EVENT_SOS_PRESSED);
  CHECK(system_state_manual_sos() && !system_state_accident_active());
  CHECK(system_state_get() == SYSTEM_STATE_EMERGENCY_REPORTING);
  system_state_handle_event(SYSTEM_EVENT_SOS_CANCELLED);
  CHECK(system_state_get() == SYSTEM_STATE_DRIVING_MONITORING);
  printf("PASS synthetic tilt_only=%d threshold=%.0f\n",
         HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY, FALL_TILT_THRESHOLD_DEG);
}
