#include <unity.h>

#include "flight/peer_evaluator.h"

using namespace rocket::core;

namespace {

PeerStatusData makeMainPeer(uint32_t rx_ms,
                            uint16_t cfg_rev = 12,
                            uint32_t hash = 0x11223344u,
                            uint8_t gnss_id = 3,
                            FlightState st = FlightState::kAscent) {
  PeerStatusData d;
  d.valid = true;
  d.fc_id = FcId::kMain;
  d.boot_session_id = 1;
  d.sequence = 50;
  d.rx_timestamp_ms = rx_ms;
  d.mission_cfg_rev = cfg_rev;
  d.manifest_hash32 = hash;
  d.gnss_expected_cfg_id = gnss_id;
  d.flight_state = st;
  d.authority_state = AuthorityState::kMainPrimary;
  return d;
}

LocalEvalContext makeBackupCtx(uint32_t now_ms, FlightState st = FlightState::kAscent) {
  LocalEvalContext ctx;
  ctx.now_ms = now_ms;
  ctx.local_fc_id = FcId::kBackup;
  ctx.local_state = st;
  ctx.local_config_valid = true;
  ctx.local_recovery_capable = true;
  ctx.local_cfg_rev = 12;
  ctx.local_manifest_hash32 = 0x11223344u;
  ctx.local_gnss_expected_cfg_id = 3;
  return ctx;
}

}  // namespace

void setUp() {}
void tearDown() {}

void testHealthyPeerStaysBackupCo2Standby() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000));
  const auto s = ev.evaluate(makeBackupCtx(1200));
  TEST_ASSERT_TRUE(s.present);
  TEST_ASSERT_TRUE(s.fresh);
  TEST_ASSERT_FALSE(s.peer_stale);
  TEST_ASSERT_TRUE(s.cfg_match);
  TEST_ASSERT_TRUE(s.gnss_match);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupCo2Standby),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(1200))));
}

void testPeerStaleDistinctFromMismatchLatch() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000));
  const auto s = ev.evaluate(makeBackupCtx(1700));  // 700 ms stale
  TEST_ASSERT_TRUE(s.peer_stale);
  TEST_ASSERT_FALSE(s.fresh);
  TEST_ASSERT_FALSE(s.mismatch_latched);  // ADR-0070: stale != mismatch!
}

void testMismatchLatchesAndNeverAutoClears() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000, 99));  // bad rev while in ASCENT
  const auto s1 = ev.evaluate(makeBackupCtx(1100));
  TEST_ASSERT_TRUE(s1.mismatch_latched);
  // Later peer matches again -> latch MUST remain set (ADR-0069).
  ev.onPeerFrame(makeMainPeer(1200, 12));
  const auto s2 = ev.evaluate(makeBackupCtx(1250));
  TEST_ASSERT_TRUE(s2.cfg_match);
  TEST_ASSERT_TRUE(s2.mismatch_latched);
}

void testMismatchAloneDoesNotTriggerTakeover() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000, 99));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupCo2Standby),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(1100))));
}

void testSustainedStaleInFlightTriggersBackupTakeover() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupTakeover),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(2100))));
}

void testMainAbortTriggersImmediateBackupTakeover() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000, 12, 0x11223344u, 3, FlightState::kAbort));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupTakeover),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(1050))));
}

void testInvalidLocalConfigDisqualifiesBackup() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1000));
  auto ctx = makeBackupCtx(5000);  // Main long stale
  ctx.local_config_valid = false;
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kNone),
                          static_cast<uint8_t>(ev.authorityState(ctx)));
}

void testWrapSafePeerAge() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(0xFFFFFF00u));  // 256 ms before wrap
  const auto s = ev.evaluate(makeBackupCtx(100u));  // age = 356 ms
  TEST_ASSERT_EQUAL_UINT32(356, s.age_ms);
  TEST_ASSERT_TRUE(s.fresh);
}

void testCrossCoreMillisSkewClampsAgeToZero() {
  PeerEvaluator ev;
  ev.onPeerFrame(makeMainPeer(1005));  // Core 0 timestamp 5 ms ahead of Core 1 now_ms
  const auto s = ev.evaluate(makeBackupCtx(1000));
  TEST_ASSERT_EQUAL_UINT32(0u, s.age_ms);
  TEST_ASSERT_TRUE(s.fresh);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupCo2Standby),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(1000))));
}

void testRestoreLatchesPreservesTakeover() {
  PeerEvaluator ev;
  ev.restoreLatches(true, true);
  TEST_ASSERT_TRUE(ev.mismatchLatched());
  TEST_ASSERT_TRUE(ev.takeoverLatched());
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(AuthorityState::kBackupTakeover),
                          static_cast<uint8_t>(ev.authorityState(makeBackupCtx(1000))));
}

void testBatteryLowReportedSeparatelyFromBrownout() {
  PeerEvaluator peer;
  auto main = makeMainPeer(1000);
  main.fault_flags = rocket::protocol::kV3FaultBatteryLow;
  peer.onPeerFrame(main);
  const auto ctx = makeBackupCtx(1020);
  TEST_ASSERT_EQUAL_UINT16(main.fault_flags, peer.evaluate(ctx).fault_flags);
  TEST_ASSERT_TRUE(peer.authorityState(ctx) == AuthorityState::kBackupCo2Standby);
  TEST_ASSERT_FALSE(peer.takeoverLatched());

  main.rx_timestamp_ms = 1040;
  main.fault_flags |= rocket::protocol::kV3FaultBrownout;
  peer.onPeerFrame(main);
  TEST_ASSERT_TRUE(peer.authorityState(makeBackupCtx(1060)) == AuthorityState::kBackupTakeover);
  TEST_ASSERT_TRUE(peer.takeoverLatched());
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testBatteryLowReportedSeparatelyFromBrownout);
  RUN_TEST(testHealthyPeerStaysBackupCo2Standby);
  RUN_TEST(testPeerStaleDistinctFromMismatchLatch);
  RUN_TEST(testMismatchLatchesAndNeverAutoClears);
  RUN_TEST(testMismatchAloneDoesNotTriggerTakeover);
  RUN_TEST(testSustainedStaleInFlightTriggersBackupTakeover);
  RUN_TEST(testMainAbortTriggersImmediateBackupTakeover);
  RUN_TEST(testInvalidLocalConfigDisqualifiesBackup);
  RUN_TEST(testWrapSafePeerAge);
  RUN_TEST(testCrossCoreMillisSkewClampsAgeToZero);
  RUN_TEST(testRestoreLatchesPreservesTakeover);
  return UNITY_END();
}
