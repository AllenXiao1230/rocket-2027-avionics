#include <unity.h>

#include "recovery/recovery_manager.h"

using namespace rocket::core;

namespace {

InterlockInputs allReadyInputs(FlightState state = FlightState::kApogee) {
  InterlockInputs in;
  in.flight_state = state;
  in.software_armed = true;
  in.physical_safe_high = true;
  in.ground_test_session_active = (state == FlightState::kTest);
  in.peer_inhibit_consistent = true;
  in.config_matched = true;
  in.gnss_qualified = true;
  in.espnow_disabled = true;
  in.fresh_auth_required = false;
  in.fatal_fault = false;
  in.channel_locked_out = false;
  in.battery_ready = true;
  in.has_recovery_authority = true;
  return in;
}

}  // namespace

void setUp() {}
void tearDown() {}

void testSafetyBuildTierEnforcedAtCompileTime() {
  RecoveryManager rm;
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  const auto out = rm.update(1000, allReadyInputs(FlightState::kApogee), true);
  TEST_ASSERT_TRUE(out.mosfet_enable);
  TEST_ASSERT_TRUE(out.pwm_active);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kCommandExecuted),
                          static_cast<uint8_t>(out.channel_state));
#elif defined(BUILD_SAFETY_GROUND_TEST)
  // Flight state MUST be blocked in ground-test build.
  const auto blocked = rm.update(1000, allReadyInputs(FlightState::kApogee), true);
  TEST_ASSERT_FALSE(blocked.mosfet_enable);
  TEST_ASSERT_FALSE(blocked.pwm_active);
  // Authorized kTest session is allowed.
  const auto ok = rm.update(1020, allReadyInputs(FlightState::kTest), true);
  TEST_ASSERT_TRUE(ok.mosfet_enable);
  TEST_ASSERT_TRUE(ok.pwm_active);
#else
  // Default BUILD_SAFETY_OBSERVE_ONLY: NEVER outputs even with every flag true.
  const auto out = rm.update(1000, allReadyInputs(FlightState::kApogee), true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_FALSE(out.pwm_active);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitObserveOnlyBuild) != 0);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kInhibited),
                          static_cast<uint8_t>(out.channel_state));
#endif
}

void testInterlockBlocksWhenEspNowActive() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.espnow_disabled = false;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitEspnowActive) != 0);
}

void testInterlockBlocksWhenPhysicalSafeLow() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.physical_safe_high = false;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitPhysicalSafeAsserted) != 0);
}

void testInterlockBlocksOnConfigMismatch() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.config_matched = false;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitConfigMismatch) != 0);
}

void testRestoreLockedOutPreventsDoubleFire() {
  RecoveryManager rm;
  rm.restoreLockedOut();
  const auto out = rm.update(2000, allReadyInputs(FlightState::kApogee), true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_FALSE(out.pwm_active);
  TEST_ASSERT_TRUE(rm.isLockedOut());
}

void testServoHardStallCutoffAt1000msAndLocksOut() {
#if defined(BUILD_SAFETY_FLIGHT_LIVE) || defined(BUILD_SAFETY_GROUND_TEST)
  RecoveryManager rm;
#if defined(BUILD_SAFETY_GROUND_TEST)
  const auto in = allReadyInputs(FlightState::kTest);
#else
  const auto in = allReadyInputs(FlightState::kApogee);
#endif
  const auto start = rm.update(1000, in, true);
  TEST_ASSERT_TRUE(start.mosfet_enable);
  const auto mid = rm.update(1980, in, false);
  TEST_ASSERT_TRUE(mid.mosfet_enable);
  TEST_ASSERT_FALSE(mid.stall_cutoff_triggered);
  const auto cut = rm.update(2000, in, false);
  TEST_ASSERT_FALSE(cut.mosfet_enable);
  TEST_ASSERT_FALSE(cut.pwm_active);
  TEST_ASSERT_TRUE(cut.stall_cutoff_triggered);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kLockedOut),
                          static_cast<uint8_t>(cut.channel_state));
  // One-shot cannot re-fire.
  const auto retry = rm.update(3000, in, true);
  TEST_ASSERT_FALSE(retry.mosfet_enable);
#else
  TEST_PASS();
#endif
}

void testStallCutoffIsMillisWrapSafe() {
#if defined(BUILD_SAFETY_FLIGHT_LIVE) || defined(BUILD_SAFETY_GROUND_TEST)
  RecoveryManager rm;
#if defined(BUILD_SAFETY_GROUND_TEST)
  const auto in = allReadyInputs(FlightState::kTest);
#else
  const auto in = allReadyInputs(FlightState::kApogee);
#endif
  const uint32_t t0 = 0xFFFFFE00u;  // 512 ms before wrap
  TEST_ASSERT_TRUE(rm.update(t0, in, true).mosfet_enable);
  TEST_ASSERT_TRUE(rm.update(400u, in, false).mosfet_enable);  // 912 ms elapsed
  const auto cut = rm.update(500u, in, false);                 // 1012 ms elapsed
  TEST_ASSERT_FALSE(cut.mosfet_enable);
  TEST_ASSERT_TRUE(cut.stall_cutoff_triggered);
#else
  TEST_PASS();
#endif
}

void testAvailableStateOnlyWhenNotObserveOnly() {
  RecoveryManager rm;
  const auto out = rm.update(1000, allReadyInputs(FlightState::kTest), false);
#if defined(BUILD_SAFETY_OBSERVE_ONLY)
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kInhibited),
                          static_cast<uint8_t>(out.channel_state));
#elif defined(BUILD_SAFETY_GROUND_TEST)
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kAvailable),
                          static_cast<uint8_t>(out.channel_state));
#else
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(ChannelState::kInhibited),
                          static_cast<uint8_t>(out.channel_state));
#endif
}

void testFreshAuthRequiredBlocksActuation() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.fresh_auth_required = true;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitFreshAuthRequired) != 0);
}

void testInFlightBackupTakeoverNotBlockedByPeerStaleOrGnssLoss() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.allow_autonomous_inflight_recovery = true;
  in.peer_inhibit_consistent = false;
  in.config_matched = false;
  in.gnss_qualified = false;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_EQUAL_UINT16(
      0,
      out.inhibit_bits & (rocket::protocol::kV3InhibitPeerInhibitMismatch |
                          rocket::protocol::kV3InhibitConfigMismatch |
                          rocket::protocol::kV3InhibitGnssUnqualified));
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  TEST_ASSERT_TRUE(out.mosfet_enable);
#else
  TEST_ASSERT_FALSE(out.mosfet_enable);
#endif
}

void testInterlockBlocksNoAuthorityAndMidPulseSafeKey() {
  RecoveryManager rm;
  auto in = allReadyInputs(FlightState::kApogee);
  in.has_recovery_authority = false;
  const auto out = rm.update(1000, in, true);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_TRUE((out.inhibit_bits & rocket::protocol::kV3InhibitPeerInhibitMismatch) != 0);

#if defined(BUILD_SAFETY_FLIGHT_LIVE) || defined(BUILD_SAFETY_GROUND_TEST)
  RecoveryManager rm2;
#if defined(BUILD_SAFETY_GROUND_TEST)
  auto in2 = allReadyInputs(FlightState::kTest);
#else
  auto in2 = allReadyInputs(FlightState::kApogee);
#endif
  TEST_ASSERT_TRUE(rm2.update(1000, in2, true).mosfet_enable);
  in2.physical_safe_high = false;  // Key reinserted mid-pulse -> MUST abort immediately!
  const auto aborted = rm2.update(1200, in2, false);
  TEST_ASSERT_FALSE(aborted.mosfet_enable);
  TEST_ASSERT_FALSE(aborted.pwm_active);
  TEST_ASSERT_TRUE(rm2.isLockedOut());
  in2.physical_safe_high = true;
  TEST_ASSERT_FALSE(rm2.update(1220, in2, true).pwm_active);
#endif
}

void testNoFlightOutputAfterCancellation() {
  for (int reason = 0; reason < 5; ++reason) {
    RecoveryManager manager;
    auto in = allReadyInputs(FlightState::kDescent);
    in.liftoff_confirmed = in.allow_autonomous_inflight_recovery = true;
    in.espnow_disabled = false;
    TEST_ASSERT_FALSE(manager.update(1000, in, true).pwm_active);
    switch (reason) {
      case 0: in.physical_safe_high = false; break;
      case 1: in.software_armed = false; break;
      case 2: in.fatal_fault = true; break;
      case 3: in.flight_state = FlightState::kLanded; break;
      case 4: in.flight_state = FlightState::kAbort; break;
    }
    TEST_ASSERT_FALSE(manager.update(1020, in, false).mosfet_enable);
    in = allReadyInputs(FlightState::kDescent);
    in.liftoff_confirmed = in.allow_autonomous_inflight_recovery = true;
    const auto out = manager.update(1040, in, false);
    TEST_ASSERT_FALSE(out.pwm_active);
    TEST_ASSERT_FALSE(out.mosfet_enable);
    TEST_ASSERT_FALSE(manager.commandExecuted());
  }
}

void testUnconfirmedLaunchDoesNotRelaxBatteryGate() {
  RecoveryManager manager;
  auto in = allReadyInputs(FlightState::kDescent);
  in.allow_autonomous_inflight_recovery = true;
  in.liftoff_confirmed = false;
  in.battery_ready = false;
  const auto out = manager.update(1000, in, true);
  TEST_ASSERT_BITS_HIGH(rocket::protocol::kV3InhibitBatteryNotReady, out.inhibit_bits);
  TEST_ASSERT_FALSE(out.mosfet_enable);
  TEST_ASSERT_FALSE(out.pwm_active);
}

void testGroundRequestCannotSurviveInhibit() {
  RecoveryManager manager;
  auto in = allReadyInputs(FlightState::kTest);
  in.physical_safe_high = false;
  TEST_ASSERT_FALSE(manager.update(1000, in, true).mosfet_enable);
  in.physical_safe_high = true;
  TEST_ASSERT_FALSE(manager.update(1020, in, false).mosfet_enable);
  TEST_ASSERT_FALSE(manager.commandExecuted());
}

void testRestoredLockSurvivesTransientInhibitAndFreshRequest() {
  RecoveryManager manager;
  manager.restoreLockedOut();
  auto in = allReadyInputs(FlightState::kDescent);
  in.liftoff_confirmed = in.allow_autonomous_inflight_recovery = true;
  for (unsigned i = 0; i < 10; ++i) {
    in.espnow_disabled = i > 1;
    const auto out = manager.update(1000 + 20 * i, in, true);
    TEST_ASSERT_TRUE(manager.isLockedOut());
    TEST_ASSERT_FALSE(out.pwm_active);
    TEST_ASSERT_FALSE(out.mosfet_enable);
  }
}

void testPulseDoesNotRestartOnRepeatedRequests() {
  RecoveryManager manager;
#if defined(BUILD_SAFETY_GROUND_TEST)
  auto in = allReadyInputs(FlightState::kTest);
#else
  auto in = allReadyInputs(FlightState::kDescent);
  in.liftoff_confirmed = in.allow_autonomous_inflight_recovery = true;
#endif
  for (uint32_t t = 0; t <= 2000; t += 20) {
    const auto out = manager.update(1000 + t, in, true);
    const bool expected_active = !kIsObserveOnlyBuild && t < 1000;
    TEST_ASSERT_EQUAL(expected_active, out.mosfet_enable);
    TEST_ASSERT_EQUAL(expected_active, out.pwm_active);
  }
  TEST_ASSERT_EQUAL(!kIsObserveOnlyBuild, manager.isLockedOut());
  TEST_ASSERT_EQUAL(!kIsObserveOnlyBuild, manager.commandExecuted());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testPulseDoesNotRestartOnRepeatedRequests);
  RUN_TEST(testNoFlightOutputAfterCancellation);
  RUN_TEST(testUnconfirmedLaunchDoesNotRelaxBatteryGate);
  RUN_TEST(testGroundRequestCannotSurviveInhibit);
  RUN_TEST(testRestoredLockSurvivesTransientInhibitAndFreshRequest);
  RUN_TEST(testSafetyBuildTierEnforcedAtCompileTime);
  RUN_TEST(testInterlockBlocksWhenEspNowActive);
  RUN_TEST(testInterlockBlocksWhenPhysicalSafeLow);
  RUN_TEST(testInterlockBlocksOnConfigMismatch);
  RUN_TEST(testRestoreLockedOutPreventsDoubleFire);
  RUN_TEST(testServoHardStallCutoffAt1000msAndLocksOut);
  RUN_TEST(testStallCutoffIsMillisWrapSafe);
  RUN_TEST(testAvailableStateOnlyWhenNotObserveOnly);
  RUN_TEST(testFreshAuthRequiredBlocksActuation);
  RUN_TEST(testInFlightBackupTakeoverNotBlockedByPeerStaleOrGnssLoss);
  RUN_TEST(testInterlockBlocksNoAuthorityAndMidPulseSafeKey);
  return UNITY_END();
}
