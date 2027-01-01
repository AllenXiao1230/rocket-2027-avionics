#include <unity.h>

#include "attestation/attestation_manager.h"
#include "security/challenge_response.h"
#include "security/dual_cmd_coordinator.h"

using namespace rocket::core;
using namespace rocket::protocol;

namespace {

const uint8_t kTestPsk[] = "rocket-2027-unit-test-shared-key";
const uint8_t kMainNonce[8] = {1, 2, 3, 4, 5, 6, 7, 8};
const uint8_t kBkpNonce[8] = {9, 10, 11, 12, 13, 14, 15, 16};

SignedCmdV3 makeSigned(const ChallengeRespV3 &resp,
                       uint8_t transport,
                       uint32_t param0 = 0,
                       uint32_t param1 = 0,
                       const uint8_t *key = kTestPsk,
                       size_t key_len = sizeof(kTestPsk) - 1) {
  SignedCmdV3 cmd;
  cmd.source_id = resp.source_id;
  cmd.transport = transport;
  cmd.cmd_code = resp.cmd_code;
  cmd.session_id = resp.session_id;
  cmd.session_counter = resp.session_counter;
  cmd.param0 = param0;
  cmd.param1 = param1;
  computeCommandMac64(key, key_len, resp.session_id, resp.main_nonce, resp.backup_nonce,
                      resp.session_counter, cmd.source_id, cmd.cmd_code, param0, param1, cmd.mac64);
  return cmd;
}

PreArmGateInputs nominalPreArm() {
  PreArmGateInputs in;
  in.main_battery_ready = true;
  in.main_physical_safe_high = true;
  in.backup_physical_safe_high = true;
  in.main_config_valid = true;
  in.backup_config_valid = true;
  in.peer_fresh = true;
  in.peer_cfg_match = true;
  in.peer_gnss_match = true;
  in.main_gnss_qualified = true;
  in.backup_gnss_qualified = true;
  in.espnow_disabled = true;
  in.dual_acceptance_valid = true;
  return in;
}

}  // namespace

void setUp() {}
void tearDown() {}

void testChallengeResponseHappyPathAndReplayBlocked() {
  ChallengeManager cm(kTestPsk, sizeof(kTestPsk) - 1);
  ChallengeRespV3 resp;
  TEST_ASSERT_TRUE(cm.issueChallenge(1000, 42, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
                                     kMainNonce, kBkpNonce, 10000, &resp));
  const auto cmd = makeSigned(resp, static_cast<uint8_t>(CmdV3Transport::kLoraPad));
  TEST_ASSERT_EQUAL_UINT16(0, cm.verifyAndConsume(2000, cmd));
  // Replay must be rejected.
  TEST_ASSERT_TRUE((cm.verifyAndConsume(2100, cmd) & kCmdV3RejectBadSession) != 0);
}

void testExpiredTtlRejected() {
  ChallengeManager cm(kTestPsk, sizeof(kTestPsk) - 1);
  ChallengeRespV3 resp;
  cm.issueChallenge(1000, 1, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
                    kMainNonce, kBkpNonce, 5000, &resp);
  const auto cmd = makeSigned(resp, static_cast<uint8_t>(CmdV3Transport::kUsbUart));
  TEST_ASSERT_EQUAL_UINT16(kCmdV3RejectExpiredTtl, cm.verifyAndConsume(7000, cmd));
}

void testWrongKeyRejected() {
  ChallengeManager cm(kTestPsk, sizeof(kTestPsk) - 1);
  ChallengeRespV3 resp;
  cm.issueChallenge(1000, 1, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
                    kMainNonce, kBkpNonce, 10000, &resp);
  const uint8_t wrong_key[] = "wrong-key-xxxxxxxxxxxxxxxxxxxxxx";
  const auto cmd = makeSigned(resp, static_cast<uint8_t>(CmdV3Transport::kUsbUart), 0, 0,
                              wrong_key, sizeof(wrong_key) - 1);
  TEST_ASSERT_EQUAL_UINT16(kCmdV3RejectBadMac, cm.verifyAndConsume(1500, cmd));
}

void testGnssConfigWriteStrictlyWiredAndSafe() {
  SignedCmdV3 cmd;
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kGnssConfigWrite);
  CommandRouteContext ctx;
  ctx.flight_state = FlightState::kSafe;
  ctx.physical_safe_low = true;

  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kUsbUart);
  TEST_ASSERT_TRUE(CommandRouter::checkPermission(cmd, ctx).accepted);

  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kLoraPad);
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);

  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kEspnowMaint);
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);

  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kUsbUart);
  ctx.flight_state = FlightState::kReady;
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);

  ctx.flight_state = FlightState::kSafe;
  ctx.physical_safe_low = false;
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);
}

void testAllCommandsHardRejectedPostLaunch() {
  SignedCmdV3 cmd;
  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kUsbUart);
  CommandRouteContext ctx;
  ctx.flight_state = FlightState::kAscent;
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kDisarmRequest);
  const auto d = CommandRouter::checkPermission(cmd, ctx);
  TEST_ASSERT_FALSE(d.accepted);
  TEST_ASSERT_TRUE((d.reject_bits & kCmdV3RejectPostLaunchLocked) != 0);
}

void testArmRejectedOverEspNow() {
  SignedCmdV3 cmd;
  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kEspnowMaint);
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kArmRequest);
  CommandRouteContext ctx;
  ctx.flight_state = FlightState::kReady;
  ctx.espnow_disabled = true;
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);
}

void testMaintDiagAndDisarmAllowedOverEspNowThroughArmed() {
  SignedCmdV3 cmd;
  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kEspnowMaint);
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kMaintDiagPeek);
  CommandRouteContext ctx;
  ctx.flight_state = FlightState::kReady;
  TEST_ASSERT_TRUE(CommandRouter::checkPermission(cmd, ctx).accepted);
  // 2026-12-30 decision (avionics#25): ESP-NOW stays active in ARMED until LAUNCH_CONFIRMED.
  ctx.flight_state = FlightState::kArmed;
  TEST_ASSERT_TRUE(CommandRouter::checkPermission(cmd, ctx).accepted);
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kDisarmRequest);
  TEST_ASSERT_TRUE(CommandRouter::checkPermission(cmd, ctx).accepted);
  ctx.flight_state = FlightState::kAscent;
  TEST_ASSERT_FALSE(CommandRouter::checkPermission(cmd, ctx).accepted);
}

void testPreArmGatePassesNominal() {
  AttestationManager am({12, 0xAABBCCDDu, 3});
  am.setMainGnssQualified(true, 3);
  am.setBackupGnssQualified(true, 3);
  TEST_ASSERT_TRUE(am.evaluatePreArm(nominalPreArm()).permitted);
}

void testPreArmGateAllowsEspNowActiveUntilLaunchConfirmed() {
  AttestationManager am({12, 0xAABBCCDDu, 3});
  auto in = nominalPreArm();
  in.espnow_disabled = false;
  TEST_ASSERT_TRUE(am.evaluatePreArm(in).permitted);
}

void testChallengeWithCounterPreventsDesyncAcrossReboots() {
  ChallengeManager bkp(kTestPsk, sizeof(kTestPsk) - 1);
  ChallengeRespV3 resp;
  // Simulate Backup receiving counter=5 directly from Main (after dropped packets).
  TEST_ASSERT_TRUE(bkp.issueChallengeWithCounter(
      1000, 100, 5, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
      kMainNonce, kBkpNonce, 10000, &resp));
  TEST_ASSERT_EQUAL_UINT32(5, resp.session_counter);
  const auto cmd5 = makeSigned(resp, static_cast<uint8_t>(CmdV3Transport::kUsbUart));
  TEST_ASSERT_EQUAL_UINT16(0, bkp.verifyAndConsume(1100, cmd5));
  // Same session_id + counter <= 5 must be rejected.
  TEST_ASSERT_FALSE(bkp.issueChallengeWithCounter(
      1200, 100, 5, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
      kMainNonce, kBkpNonce, 10000, &resp));
  // New session_id (e.g. after Main reboot) resets safely with fresh nonces.
  TEST_ASSERT_TRUE(bkp.issueChallengeWithCounter(
      1300, 200, 1, 1, static_cast<uint8_t>(CmdV3CmdCode::kDisarmRequest),
      kMainNonce, kBkpNonce, 10000, &resp));
}

void testPreArmGateBlocksConfigMismatchAndGnssMismatch() {
  AttestationManager am({12, 0xAABBCCDDu, 3});
  am.setMainGnssQualified(true, 9);  // wrong GNSS cfg id
  auto in = nominalPreArm();
  in.peer_cfg_match = false;
  const auto res = am.evaluatePreArm(in);
  TEST_ASSERT_FALSE(res.permitted);
  TEST_ASSERT_TRUE((res.reject_bits & kCmdV3RejectConfigMismatch) != 0);
  TEST_ASSERT_TRUE((res.reject_bits & kCmdV3RejectGnssUnqualified) != 0);
}

void testInhibitFaultRequiresFreshAuthorization() {
  AttestationManager am({12, 0xAABBCCDDu, 3});
  am.setMainGnssQualified(true, 3);
  am.setBackupGnssQualified(true, 3);
  am.onInhibitFault();
  const auto r1 = am.evaluatePreArm(nominalPreArm());
  TEST_ASSERT_FALSE(r1.permitted);
  TEST_ASSERT_TRUE((r1.reject_bits & kCmdV3RejectFreshAuthRequired) != 0);
  am.clearFreshAuthAfterNewSession();
  TEST_ASSERT_TRUE(am.evaluatePreArm(nominalPreArm()).permitted);
}

void testShortOrNullPskFailsClosed() {
  const uint8_t short_key[] = "too-short";
  ChallengeManager cm_short(short_key, sizeof(short_key) - 1);
  ChallengeRespV3 resp;
  TEST_ASSERT_FALSE(cm_short.issueChallenge(
      1000, 1, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
      kMainNonce, kBkpNonce, 10000, &resp));
  SignedCmdV3 cmd;
  TEST_ASSERT_EQUAL_UINT16(kCmdV3RejectBadMac, cm_short.verifyAndConsume(1500, cmd));

  ChallengeManager cm_null(nullptr, 0);
  TEST_ASSERT_FALSE(cm_null.issueChallenge(
      1000, 1, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
      kMainNonce, kBkpNonce, 10000, &resp));
  TEST_ASSERT_EQUAL_UINT16(kCmdV3RejectBadMac, cm_null.verifyAndConsume(1500, cmd));
}

void testRtcSyncRejectsOutOfRangeEpoch() {
  SignedCmdV3 cmd;
  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kUsbUart);
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kRtcSync);
  CommandRouteContext ctx;
  ctx.flight_state = FlightState::kSafe;

  cmd.param0 = 1700000000u;  // before 2024-01-01
  TEST_ASSERT_TRUE((CommandRouter::checkPermission(cmd, ctx).reject_bits & kCmdV3RejectInvalidParam) != 0);

  cmd.param0 = 4200000000u;  // after 2100-01-01
  TEST_ASSERT_TRUE((CommandRouter::checkPermission(cmd, ctx).reject_bits & kCmdV3RejectInvalidParam) != 0);

  cmd.param0 = 1767225600u;  // 2026-01-01
  TEST_ASSERT_TRUE(CommandRouter::checkPermission(cmd, ctx).accepted);
}

void testChallengeSetPskInvalidatesSessionAndLocksOutWhenShort() {
  ChallengeManager cm(kTestPsk, sizeof(kTestPsk) - 1);
  ChallengeRespV3 resp;
  TEST_ASSERT_TRUE(cm.hasValidPsk());
  TEST_ASSERT_TRUE(cm.issueChallenge(1000, 7, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
                                     kMainNonce, kBkpNonce, 10000, &resp));
  TEST_ASSERT_TRUE(cm.hasActiveSession());
  cm.setPsk(nullptr, 0);
  TEST_ASSERT_FALSE(cm.hasValidPsk());
  TEST_ASSERT_FALSE(cm.hasActiveSession());
  TEST_ASSERT_FALSE(cm.issueChallenge(1000, 8, 1, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest),
                                      kMainNonce, kBkpNonce, 10000, &resp));
}

void testMainDualCmdCoordinatorMatrixAndTimeout() {
  MainDualCmdCoordinator coord(500);
  SignedCmdV3 cmd;
  cmd.source_id = 1;
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kArmRequest);
  cmd.session_id = 42;

  // Main rejects -> never commit even if Backup accepts.
  coord.beginSignedCmd(42, 1000, CmdV3Transport::kUsbUart, cmd, kCmdV3RejectBadMac, FlightState::kReady);
  auto r1 = coord.onBackupDecision(42, static_cast<uint8_t>(CmdV3AckStatus::kAccepted), 0,
                                   static_cast<uint8_t>(FlightState::kReady));
  TEST_ASSERT_TRUE(r1.valid);
  TEST_ASSERT_FALSE(r1.should_apply_and_commit);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(CmdV3AckStatus::kRejected), r1.ack.overall_status);

  // Backup rejects -> never commit even if Main accepts.
  coord.beginSignedCmd(43, 1000, CmdV3Transport::kUsbUart, cmd, 0, FlightState::kReady);
  auto r2 = coord.onBackupDecision(43, static_cast<uint8_t>(CmdV3AckStatus::kRejected),
                                   kCmdV3RejectConfigMismatch, static_cast<uint8_t>(FlightState::kReady));
  TEST_ASSERT_TRUE(r2.valid);
  TEST_ASSERT_FALSE(r2.should_apply_and_commit);

  // Timeout at >= 500 ms -> kTimeout + kCmdV3RejectPeerTimeout.
  coord.beginSignedCmd(44, 1000, CmdV3Transport::kLoraPad, cmd, 0, FlightState::kReady);
  TEST_ASSERT_FALSE(coord.pollTimeout(1499).valid);
  auto rt = coord.pollTimeout(1500);
  TEST_ASSERT_TRUE(rt.valid);
  TEST_ASSERT_FALSE(rt.should_apply_and_commit);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(CmdV3AckStatus::kTimeout), rt.ack.backup_status);
  TEST_ASSERT_EQUAL_UINT16(kCmdV3RejectPeerTimeout, rt.ack.backup_reject_bits);
}

void testBackupTwoPhaseCommitSingleUseAndExpiry() {
  BackupTwoPhaseCommit bpc(500);
  bpc.stageApproved(10, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest), 1000);
  // Mismatched session or cmd consumes/rejects.
  TEST_ASSERT_FALSE(bpc.consumeCommit(99, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest), 1100));
  TEST_ASSERT_FALSE(bpc.hasPending());

  // Valid commit succeeds once; second commit fails.
  bpc.stageApproved(11, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest), 2000);
  TEST_ASSERT_TRUE(bpc.consumeCommit(11, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest), 2500));
  TEST_ASSERT_FALSE(bpc.consumeCommit(11, static_cast<uint8_t>(CmdV3CmdCode::kArmRequest), 2500));

  // Expired commit (> 500 ms) rejected.
  bpc.stageApproved(12, static_cast<uint8_t>(CmdV3CmdCode::kDisarmRequest), 3000);
  TEST_ASSERT_FALSE(bpc.consumeCommit(12, static_cast<uint8_t>(CmdV3CmdCode::kDisarmRequest), 3501));
}

void testArmNeedsFreshValidMainBattery() {
  AttestationManager am({12, 0xAABBCCDDu, 3});
  auto in = nominalPreArm();
  struct Sample {
    bool valid;
    uint16_t mv;
    uint32_t age;
    bool ok;
  };
  const Sample samples[] = {{true, 6600, 500, true}, {true, 6599, 0, false},
                            {false, 7200, 0, false}, {true, 0, 0, false},
                            {true, UINT16_MAX, 0, false}, {true, 7200, 501, false}};
  for (const auto &sample : samples) {
    const uint32_t now = 30;  // Includes wrap-around.
    const bool valid = mainBatteryValid(sample.valid, sample.mv, now, now - sample.age);
    in.main_battery_ready = mainBatteryReady(valid, sample.mv);
    const auto result = am.evaluatePreArm(in);
    TEST_ASSERT_EQUAL(sample.ok, result.permitted);
    if (!sample.ok) {
      TEST_ASSERT_BITS_HIGH(rocket::protocol::kCmdV3RejectFlightPhaseForbidden, result.reject_bits);
    }
  }
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testArmNeedsFreshValidMainBattery);
  RUN_TEST(testChallengeResponseHappyPathAndReplayBlocked);
  RUN_TEST(testExpiredTtlRejected);
  RUN_TEST(testWrongKeyRejected);
  RUN_TEST(testGnssConfigWriteStrictlyWiredAndSafe);
  RUN_TEST(testAllCommandsHardRejectedPostLaunch);
  RUN_TEST(testArmRejectedOverEspNow);
  RUN_TEST(testMaintDiagAndDisarmAllowedOverEspNowThroughArmed);
  RUN_TEST(testPreArmGatePassesNominal);
  RUN_TEST(testPreArmGateAllowsEspNowActiveUntilLaunchConfirmed);
  RUN_TEST(testChallengeWithCounterPreventsDesyncAcrossReboots);
  RUN_TEST(testPreArmGateBlocksConfigMismatchAndGnssMismatch);
  RUN_TEST(testInhibitFaultRequiresFreshAuthorization);
  RUN_TEST(testShortOrNullPskFailsClosed);
  RUN_TEST(testRtcSyncRejectsOutOfRangeEpoch);
  RUN_TEST(testChallengeSetPskInvalidatesSessionAndLocksOutWhenShort);
  RUN_TEST(testMainDualCmdCoordinatorMatrixAndTimeout);
  RUN_TEST(testBackupTwoPhaseCommitSingleUseAndExpiry);
  return UNITY_END();
}
