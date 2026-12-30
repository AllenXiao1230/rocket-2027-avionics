#include <unity.h>

#include "flight/flight_state_machine.h"

using namespace rocket::core;

namespace {

void armMachine(FlightStateMachine &fsm, uint32_t t0 = 100) {
  FlightInputs in;
  in.now_ms = t0;
  in.physical_safe_high = true;
  in.altitude_valid = true;
  in.altitude_m = 10.0f;
  fsm.update(in);  // SAFE -> READY
  in.now_ms = t0 + 20;
  in.arm_authorized = true;
  fsm.update(in);  // READY -> ARMED
}

void triggerLiftoffAndConfirm(FlightStateMachine &fsm, uint32_t start_ms) {
  FlightInputs in;
  in.physical_safe_high = true;
  in.acceleration_valid = true;
  in.acceleration_magnitude_g = 6.0f;
  in.altitude_valid = true;
  in.altitude_m = 10.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = 20.0f;
  for (uint32_t t = start_ms; t <= start_ms + 120; t += 20) {
    in.now_ms = t;
    fsm.update(in);
  }
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kAscent),
                          static_cast<uint8_t>(fsm.state()));
  // Accumulate > 40 m AGL for 5 s to latch liftoff_confirmed
  in.altitude_m = 1000.0f;
  in.acceleration_magnitude_g = 1.0f;
  for (uint32_t t = start_ms + 140; t <= start_ms + 5200; t += 20) {
    in.now_ms = t;
    fsm.update(in);
  }
  TEST_ASSERT_TRUE(fsm.liftoffConfirmed());
}

void reachApogee(FlightStateMachine &fsm, uint32_t start_ms) {
  FlightInputs in;
  in.physical_safe_high = true;
  in.altitude_valid = true;
  in.altitude_m = 2900.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = -3.0f;
  for (uint32_t t = start_ms; t <= start_ms + 600; t += 20) {
    in.now_ms = t;
    fsm.update(in);
  }
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kApogee),
                          static_cast<uint8_t>(fsm.state()));
}

}  // namespace

void setUp() {}
void tearDown() {}

void testSafeReadyArmedTransitions() {
  FlightStateMachine fsm(FcId::kMain);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kSafe),
                          static_cast<uint8_t>(fsm.state()));
  armMachine(fsm);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kArmed),
                          static_cast<uint8_t>(fsm.state()));
}

void testDisarmReturnsToReady() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  FlightInputs in;
  in.now_ms = 200;
  in.physical_safe_high = true;
  in.disarm_requested = true;
  fsm.update(in);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kReady),
                          static_cast<uint8_t>(fsm.state()));
}

void testLiftoffHoldRequires100ms() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  FlightInputs in;
  in.physical_safe_high = true;
  in.acceleration_valid = true;
  in.acceleration_magnitude_g = 5.0f;
  in.now_ms = 200;
  fsm.update(in);
  in.now_ms = 280;
  fsm.update(in);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kArmed),
                          static_cast<uint8_t>(fsm.state()));
  in.now_ms = 300;
  fsm.update(in);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kAscent),
                          static_cast<uint8_t>(fsm.state()));
}

void testPadBump4gNeverFiresCo2AndReverts() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  FlightInputs in;
  in.physical_safe_high = true;
  in.acceleration_valid = true;
  in.acceleration_magnitude_g = 4.0f;
  in.altitude_valid = true;
  in.altitude_m = 10.0f;
  for (uint32_t t = 200; t <= 440; t += 20) {
    in.now_ms = t;
    fsm.update(in);
  }
  in.acceleration_magnitude_g = 1.0f;
  bool fired = false;
  for (uint32_t t = 460; t <= 13000; t += 20) {
    in.now_ms = t;
    if (fsm.update(in).drogue_request) fired = true;
  }
  TEST_ASSERT_FALSE(fired);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kReady),
                          static_cast<uint8_t>(fsm.state()));
}

void testMainFiresCo2ImmediatelyAfterDrogueCriteria() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  triggerLiftoffAndConfirm(fsm, 200);
  reachApogee(fsm, 6000);
  FlightInputs in;
  in.physical_safe_high = true;
  in.altitude_valid = true;
  in.altitude_m = 2850.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = -5.0f;
  in.authority_state = AuthorityState::kMainPrimary;
  uint32_t fire_t = 0;
  for (uint32_t t = 6700; t <= 9000; t += 20) {
    in.now_ms = t;
    if (fsm.update(in).drogue_request) {
      fire_t = t;
      break;
    }
  }
  TEST_ASSERT_TRUE(fire_t > 0);
  // after_apogee(500) + drogue_hold(500) -> ~1.0 s from apogee (~6560)
  TEST_ASSERT_UINT32_WITHIN(200, 7600, fire_t);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kDescent),
                          static_cast<uint8_t>(fsm.state()));
}

void testBackupNominalHoldsFireUntilTakeover() {
  // ADR-0017 / avionics#20 (2026-12-30): NO unconditional 800 ms double-fire.
  FlightStateMachine main_fsm(FcId::kMain);
  FlightStateMachine bkp_fsm(FcId::kBackup);
  armMachine(main_fsm);
  armMachine(bkp_fsm);
  triggerLiftoffAndConfirm(main_fsm, 200);
  triggerLiftoffAndConfirm(bkp_fsm, 200);
  reachApogee(main_fsm, 6000);
  reachApogee(bkp_fsm, 6000);

  FlightInputs in_m, in_b;
  in_m.physical_safe_high = in_b.physical_safe_high = true;
  in_m.altitude_valid = in_b.altitude_valid = true;
  in_m.altitude_m = in_b.altitude_m = 2850.0f;
  in_m.vertical_speed_valid = in_b.vertical_speed_valid = true;
  in_m.vertical_speed_mps = in_b.vertical_speed_mps = -5.0f;
  in_m.authority_state = AuthorityState::kMainPrimary;
  in_b.authority_state = AuthorityState::kBackupCo2Standby;

  bool main_fired = false;
  bool bkp_fired = false;
  for (uint32_t t = 6700; t <= 12000; t += 20) {
    in_m.now_ms = in_b.now_ms = t;
    if (main_fsm.update(in_m).drogue_request) main_fired = true;
    if (bkp_fsm.update(in_b).drogue_request) bkp_fired = true;
  }
  TEST_ASSERT_TRUE(main_fired);
  TEST_ASSERT_FALSE(bkp_fired);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kApogee),
                          static_cast<uint8_t>(bkp_fsm.state()));

  // If Main fails later while Backup is still waiting in kApogee, Backup fires immediately!
  in_b.now_ms = 12020;
  in_b.authority_state = AuthorityState::kBackupTakeover;
  const auto ev = bkp_fsm.update(in_b);
  TEST_ASSERT_TRUE(ev.drogue_request);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kDescent),
                          static_cast<uint8_t>(bkp_fsm.state()));
}

void testBackupTakeoverFiresWithZeroDelay() {
  FlightStateMachine main_fsm(FcId::kMain);
  FlightStateMachine bkp_fsm(FcId::kBackup);
  armMachine(main_fsm);
  armMachine(bkp_fsm);
  triggerLiftoffAndConfirm(main_fsm, 200);
  triggerLiftoffAndConfirm(bkp_fsm, 200);
  reachApogee(main_fsm, 6000);
  reachApogee(bkp_fsm, 6000);

  FlightInputs in_m, in_b;
  in_m.physical_safe_high = in_b.physical_safe_high = true;
  in_m.altitude_valid = in_b.altitude_valid = true;
  in_m.altitude_m = in_b.altitude_m = 2850.0f;
  in_m.vertical_speed_valid = in_b.vertical_speed_valid = true;
  in_m.vertical_speed_mps = in_b.vertical_speed_mps = -5.0f;
  in_m.authority_state = AuthorityState::kMainPrimary;
  in_b.authority_state = AuthorityState::kBackupTakeover;

  uint32_t t_main = 0, t_bkp = 0;
  for (uint32_t t = 6700; t <= 10000; t += 20) {
    in_m.now_ms = in_b.now_ms = t;
    if (main_fsm.update(in_m).drogue_request && t_main == 0) t_main = t;
    if (bkp_fsm.update(in_b).drogue_request && t_bkp == 0) t_bkp = t;
  }
  TEST_ASSERT_EQUAL_UINT32(t_main, t_bkp);
}

void testBaroFailure25sFallback() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  FlightInputs in;
  in.physical_safe_high = true;
  in.acceleration_valid = true;
  in.acceleration_magnitude_g = 6.0f;
  for (uint32_t t = 200; t <= 320; t += 20) {
    in.now_ms = t;
    fsm.update(in);
  }
  in.acceleration_magnitude_g = 0.0f;
  in.altitude_valid = false;
  bool drogue = false;
  for (uint32_t t = 340; t <= 27000; t += 100) {
    in.now_ms = t;
    if (fsm.update(in).drogue_request) drogue = true;
  }
  TEST_ASSERT_TRUE(drogue);
}

void testInFlightRebootRestoreDoesNotDoubleFire() {
  FlightStateMachine fsm(FcId::kMain);
  fsm.restoreInFlightState(FlightState::kApogee, 20000, 10.0f, true, true, true, 50);
  FlightInputs in;
  in.now_ms = 2000;
  in.altitude_valid = true;
  in.altitude_m = 2850.0f;
  const auto ev = fsm.update(in);
  TEST_ASSERT_FALSE(ev.drogue_request);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kDescent),
                          static_cast<uint8_t>(fsm.state()));
}

void testMainObservationAt300mAgl() {
  FlightStateMachine fsm(FcId::kMain);
  fsm.restoreInFlightState(FlightState::kDescent, 60000, 10.0f, true, true, true, 1000);
  FlightInputs in;
  in.altitude_valid = true;
  in.altitude_m = 280.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = -8.0f;
  bool obs = false;
  for (uint32_t t = 1020; t <= 1800; t += 20) {
    in.now_ms = t;
    if (fsm.update(in).main_observation_satisfied) obs = true;
  }
  TEST_ASSERT_TRUE(obs);
}

void testLandingDetected() {
  FlightStateMachine fsm(FcId::kMain);
  fsm.restoreInFlightState(FlightState::kDescent, 90000, 10.0f, true, true, true, 1000);
  FlightInputs in;
  in.altitude_valid = true;
  in.altitude_m = 15.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = -0.2f;
  bool landed = false;
  for (uint32_t t = 1020; t <= 1800; t += 20) {
    in.now_ms = t;
    if (fsm.update(in).landed_detected) landed = true;
  }
  TEST_ASSERT_TRUE(landed);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(FlightState::kLanded),
                          static_cast<uint8_t>(fsm.state()));
}

void testDrogueBlockedBelow2500mAgl() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  triggerLiftoffAndConfirm(fsm, 200);
  reachApogee(fsm, 6000);
  FlightInputs in;
  in.physical_safe_high = true;
  in.altitude_valid = true;
  in.altitude_m = 1500.0f;  // Below 2500 m AGL guard!
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = -5.0f;
  bool fired = false;
  for (uint32_t t = 6700; t <= 10000; t += 20) {
    in.now_ms = t;
    if (fsm.update(in).drogue_request) fired = true;
  }
  TEST_ASSERT_FALSE(fired);
}

void testStuckAscentBaroFreezeFallback() {
  FlightStateMachine fsm(FcId::kMain);
  armMachine(fsm);
  triggerLiftoffAndConfirm(fsm, 200);
  // Simulate frozen baro: altitude_valid=true, vertical_speed=0.0 m/s forever.
  FlightInputs in;
  in.physical_safe_high = true;
  in.altitude_valid = true;
  in.altitude_m = 2000.0f;
  in.vertical_speed_valid = true;
  in.vertical_speed_mps = 0.0f;
  bool drogue = false;
  for (uint32_t t = 5500; t <= 35000; t += 100) {
    in.now_ms = t;
    if (fsm.update(in).drogue_request) drogue = true;
  }
  TEST_ASSERT_TRUE(drogue);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testSafeReadyArmedTransitions);
  RUN_TEST(testDisarmReturnsToReady);
  RUN_TEST(testLiftoffHoldRequires100ms);
  RUN_TEST(testPadBump4gNeverFiresCo2AndReverts);
  RUN_TEST(testMainFiresCo2ImmediatelyAfterDrogueCriteria);
  RUN_TEST(testBackupNominalHoldsFireUntilTakeover);
  RUN_TEST(testBackupTakeoverFiresWithZeroDelay);
  RUN_TEST(testBaroFailure25sFallback);
  RUN_TEST(testInFlightRebootRestoreDoesNotDoubleFire);
  RUN_TEST(testMainObservationAt300mAgl);
  RUN_TEST(testLandingDetected);
  RUN_TEST(testDrogueBlockedBelow2500mAgl);
  RUN_TEST(testStuckAscentBaroFreezeFallback);
  return UNITY_END();
}
