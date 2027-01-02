// Acceptance cases for #29 and #31. Native simulations only.
// Supply synthetic sensor data to the real FSM, interlock and channel manager.
#include <unity.h>
#include "flight/flight_state_machine.h"
#include "recovery/recovery_manager.h"

using namespace rocket::core;

void setUp() {}
void tearDown() {}

namespace {
struct Path {
  FlightStateMachine fsm;
  RecoveryManager manager;
  FlightInputs flight;
  InterlockInputs gates;
  unsigned requests = 0;
  unsigned starts = 0;
  uint32_t started_at = 0;
  bool running = false;

  explicit Path(FcId role) : fsm(role) {
    fsm.restoreInFlightState(FlightState::kApogee, 26000, 0, true, true, false, 1000);
    flight.physical_safe_high = flight.arm_authorized = true;
    flight.altitude_valid = flight.vertical_speed_valid = true;
    flight.altitude_m = 2700;
    flight.vertical_speed_mps = -8;
    gates.physical_safe_high = gates.software_armed = true;
    gates.has_recovery_authority = true;
    gates.peer_inhibit_consistent = gates.config_matched = gates.gnss_qualified = true;
  }

  RecoveryOutput tick(uint32_t now) {
    flight.now_ms = now;
    flight.physical_safe_high = gates.physical_safe_high;
    flight.arm_authorized = gates.software_armed;
    flight.fatal_fault = gates.fatal_fault;
    const auto event = fsm.update(flight);
    requests += event.drogue_request;
    gates.flight_state = fsm.state();
    gates.allow_autonomous_inflight_recovery = fsm.isInFlight();
    gates.liftoff_confirmed = fsm.liftoffConfirmed();
    const auto out = manager.update(now, gates, event.drogue_request);
    if (out.pwm_active && !running) {
      ++starts;
      started_at = now;
    }
    running = out.pwm_active;
    return out;
  }
};

void testHealthyPairIndependentOfTakeover() {
  Path main(FcId::kMain), backup(FcId::kBackup);
  for (uint32_t t = 1000; t < 5000; t += 20) {
    main.tick(t);
    backup.tick(t);
  }
  TEST_ASSERT_EQUAL_UINT(1, main.requests);
  TEST_ASSERT_EQUAL_UINT(1, backup.requests);
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  TEST_ASSERT_EQUAL_UINT(1, main.starts);
  TEST_ASSERT_EQUAL_UINT(1, backup.starts);
  TEST_ASSERT_EQUAL_UINT32(main.started_at, backup.started_at);
#else
  TEST_ASSERT_EQUAL_UINT(0, main.starts + backup.starts);
#endif
}

void testLowBatteryAtRequestAndSustained() {
  unsigned starts[2] = {};
  uint32_t times[2] = {};
  for (int sustained = 0; sustained <= 1; ++sustained) {
    Path main(FcId::kMain);
    for (uint32_t t = 1000; t <= 7000; t += 20) {
      main.gates.battery_ready = !sustained && t != 2000;
      main.tick(t);
    }
    TEST_ASSERT_EQUAL_UINT(1, main.requests);
    starts[sustained] = main.starts;
    times[sustained] = main.started_at;
  }
  for (int i = 0; i < 2; ++i) {
    const bool live = kBuildSafetyMode == BuildSafetyMode::kFlightLive;
    TEST_ASSERT_EQUAL_UINT(live ? 1 : 0, starts[i]);
    TEST_ASSERT_EQUAL_UINT32(live ? 2000 : 0, times[i]);
  }
}

void testTransientRadioInhibitDoesNotLoseRequest() {
  Path path(FcId::kMain);
  for (uint32_t t = 1000; t < 5000; t += 20) {
    path.gates.espnow_disabled = t >= 2100;
    path.tick(t);
    if (t < 2100) TEST_ASSERT_FALSE(path.running);
  }
  TEST_ASSERT_EQUAL_UINT(1, path.requests);
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  TEST_ASSERT_EQUAL_UINT(1, path.starts);
  TEST_ASSERT_EQUAL_UINT32(2100, path.started_at);
#else
  TEST_ASSERT_EQUAL_UINT(0, path.starts);
#endif
}

void testOneSideInhibitedNeverBlocksHealthyPeer() {
  Path main(FcId::kMain), backup(FcId::kBackup);
  main.gates.physical_safe_high = false;
  for (uint32_t t = 1000; t < 5000; t += 20) {
    main.tick(t);
    backup.tick(t);
  }
  TEST_ASSERT_EQUAL_UINT(0, main.starts);
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  TEST_ASSERT_EQUAL_UINT(1, backup.starts);
#else
  TEST_ASSERT_EQUAL_UINT(0, backup.starts);
#endif
}
}  // namespace

void testIndependentCriteriaWithDelayedMainAndNoPeer() {
  Path main(FcId::kMain), backup(FcId::kBackup);
  backup.gates.peer_inhibit_consistent = backup.gates.config_matched = false;
  backup.gates.gnss_qualified = false;
  for (uint32_t t = 1000; t < 5000; t += 20) {
    main.flight.altitude_m = t < 1800 ? 2300 : 2700;
    main.tick(t);
    backup.tick(t);
    if (t == 2000) {
      TEST_ASSERT_EQUAL_UINT(0, main.requests);
      TEST_ASSERT_EQUAL_UINT(1, backup.requests);
    }
  }
  TEST_ASSERT_EQUAL_UINT(1, main.requests);
  TEST_ASSERT_EQUAL_UINT(1, backup.requests);
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  TEST_ASSERT_EQUAL_UINT32(2000, backup.started_at);
  TEST_ASSERT_EQUAL_UINT32(2300, main.started_at);
#else
  TEST_ASSERT_EQUAL_UINT(0, main.starts + backup.starts);
#endif
}

void testReauthorizationAndRadioMustBothClear() {
  Path path(FcId::kBackup);
  for (uint32_t t = 1000; t <= 4000; t += 20) {
    path.gates.fresh_auth_required = t < 2220;
    path.gates.espnow_disabled = t >= 2100;
    const auto out = path.tick(t);
    if (t >= 2000 && t < 2220) {
      TEST_ASSERT_FALSE(out.pwm_active);
      TEST_ASSERT_FALSE(path.manager.commandExecuted());
      if (kBuildSafetyMode == BuildSafetyMode::kFlightLive) {
        TEST_ASSERT_TRUE(out.channel_state == ChannelState::kRequested);
      }
    }
  }
  TEST_ASSERT_EQUAL_UINT(1, path.requests);
  if (kBuildSafetyMode == BuildSafetyMode::kFlightLive) {
    TEST_ASSERT_EQUAL_UINT(1, path.starts);
    TEST_ASSERT_EQUAL_UINT32(2220, path.started_at);
  } else {
    TEST_ASSERT_EQUAL_UINT(0, path.starts);
  }
}

void testPendingCannotSurviveHardInhibitOrLanding() {
  for (unsigned reason = 0; reason < 5; ++reason) {
    Path path(FcId::kBackup);
    for (uint32_t t = 1000; t < 6000; t += 20) {
      path.gates.espnow_disabled = t >= 3000;
      path.gates.physical_safe_high = !(reason == 0 && t == 2040);
      path.gates.software_armed = !(reason == 1 && t == 2040);
      path.gates.fatal_fault = reason == 2 && t == 2040;
      path.gates.has_recovery_authority = !(reason == 3 && t == 2040);
      path.flight.water_detected = reason == 4 && t >= 2040;
      path.tick(t);
    }
    TEST_ASSERT_EQUAL_UINT(1, path.requests);
    TEST_ASSERT_EQUAL_UINT(0, path.starts);
    TEST_ASSERT_FALSE(path.manager.commandExecuted());
    if (reason == 4) TEST_ASSERT_TRUE(path.fsm.state() == FlightState::kLanded);
  }
}

void testPendingIsNotReplayedAfterReset() {
  Path path(FcId::kMain);
  path.gates.espnow_disabled = false;
  for (uint32_t t = 1000; t <= 2000; t += 20) path.tick(t);
  TEST_ASSERT_EQUAL_UINT(1, path.requests);
  TEST_ASSERT_FALSE(path.manager.commandExecuted());
  path.manager.reset();
  path.fsm.restoreInFlightState(FlightState::kDescent, 27000, 0, true, true, false, 2020);
  path.gates.espnow_disabled = true;
  for (uint32_t t = 2020; t <= 5000; t += 20) path.tick(t);
  TEST_ASSERT_EQUAL_UINT(0, path.starts);
  TEST_ASSERT_EQUAL_UINT(1, path.requests);
}

void testAcceptanceIsCheckpointedBeforePulseEnds() {
  Path path(FcId::kBackup);
  for (uint32_t now = 1000; now <= 2000; now += 20) path.tick(now);
  const bool consumed = path.manager.checkpointLockedOut();
  TEST_ASSERT_EQUAL(kBuildSafetyMode == BuildSafetyMode::kFlightLive, consumed);
  if (consumed) {
    TEST_ASSERT_TRUE(path.running);
    TEST_ASSERT_FALSE(path.manager.isLockedOut());
  }
  RecoveryManager restored;
  if (consumed) restored.restoreLockedOut();
  TEST_ASSERT_FALSE(restored.update(2020, path.gates, true).pwm_active);
}

void testConfirmedLaunchControlsRadioShutdown() {
  TEST_ASSERT_FALSE(FlightStateMachine::shouldStopMaintenance(false, true));
  TEST_ASSERT_TRUE(FlightStateMachine::shouldStopMaintenance(true, true));
  TEST_ASSERT_FALSE(FlightStateMachine::shouldStopMaintenance(true, false));
}

void testUnconfirmedLowBatteryRetainsInhibitEvenInDescent() {
  Path path(FcId::kMain);
  path.fsm.restoreInFlightState(FlightState::kApogee, 26000, 0, true, false, false, 1000);
  path.gates.battery_ready = false;
  for (uint32_t t = 1000; t <= 2500; t += 20) {
    const auto out = path.tick(t);
    TEST_ASSERT_BITS_HIGH(rocket::protocol::kV3InhibitBatteryNotReady, out.inhibit_bits);
  }
  TEST_ASSERT_EQUAL_UINT(1, path.requests);
  path.gates.battery_ready = true;
  path.tick(2520);
  TEST_ASSERT_EQUAL_UINT(0, path.starts);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testAcceptanceIsCheckpointedBeforePulseEnds);
  RUN_TEST(testConfirmedLaunchControlsRadioShutdown);
  RUN_TEST(testUnconfirmedLowBatteryRetainsInhibitEvenInDescent);
  RUN_TEST(testIndependentCriteriaWithDelayedMainAndNoPeer);
  RUN_TEST(testReauthorizationAndRadioMustBothClear);
  RUN_TEST(testPendingCannotSurviveHardInhibitOrLanding);
  RUN_TEST(testPendingIsNotReplayedAfterReset);
  RUN_TEST(testHealthyPairIndependentOfTakeover);
  RUN_TEST(testLowBatteryAtRequestAndSustained);
  RUN_TEST(testTransientRadioInhibitDoesNotLoseRequest);
  RUN_TEST(testOneSideInhibitedNeverBlocksHealthyPeer);
  return UNITY_END();
}
