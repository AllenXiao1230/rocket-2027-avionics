#include "security/dual_cmd_coordinator.h"

#include <string.h>

namespace rocket {
namespace core {

MainDualCmdCoordinator::MainDualCmdCoordinator(uint32_t timeout_ms)
    : timeout_ms_(timeout_ms) {}

void MainDualCmdCoordinator::reset() {
  pending_chal_ = PendingChallengeState();
  pending_cmd_ = PendingSignedCmdState();
}

void MainDualCmdCoordinator::beginChallenge(uint32_t session_id,
                                            uint32_t now_ms,
                                            protocol::CmdV3Transport transport,
                                            const protocol::ChallengeReqV3 &req,
                                            const uint8_t main_nonce[8]) {
  pending_chal_ = PendingChallengeState();
  pending_chal_.active = true;
  pending_chal_.session_id = session_id;
  pending_chal_.started_ms = now_ms;
  pending_chal_.transport = transport;
  pending_chal_.req = req;
  if (main_nonce != nullptr) {
    memcpy(pending_chal_.main_nonce, main_nonce, sizeof(pending_chal_.main_nonce));
  }
}

bool MainDualCmdCoordinator::onBackupNonce(uint32_t session_id,
                                           PendingChallengeState *out_challenge) {
  if (!pending_chal_.active || pending_chal_.session_id != session_id) {
    return false;
  }
  if (out_challenge != nullptr) {
    *out_challenge = pending_chal_;
  }
  pending_chal_.active = false;
  return true;
}

void MainDualCmdCoordinator::beginSignedCmd(uint32_t session_id,
                                            uint32_t now_ms,
                                            protocol::CmdV3Transport transport,
                                            const protocol::SignedCmdV3 &cmd,
                                            uint16_t main_reject_bits,
                                            FlightState main_state) {
  pending_cmd_ = PendingSignedCmdState();
  pending_cmd_.active = true;
  pending_cmd_.session_id = session_id;
  pending_cmd_.started_ms = now_ms;
  pending_cmd_.transport = transport;
  pending_cmd_.cmd = cmd;
  pending_cmd_.main_reject_bits = main_reject_bits;
  pending_cmd_.main_status = static_cast<uint8_t>(
      main_reject_bits == 0 ? protocol::CmdV3AckStatus::kAccepted
                            : protocol::CmdV3AckStatus::kRejected);
  pending_cmd_.main_state = static_cast<uint8_t>(main_state);
}

DualDecisionResult MainDualCmdCoordinator::finalize(uint8_t backup_status,
                                                    uint16_t backup_reject_bits,
                                                    uint8_t backup_state) {
  DualDecisionResult res;
  res.valid = true;
  res.transport = pending_cmd_.transport;
  res.cmd = pending_cmd_.cmd;
  res.ack.source_id = pending_cmd_.cmd.source_id;
  res.ack.cmd_code = pending_cmd_.cmd.cmd_code;
  res.ack.session_id = pending_cmd_.session_id;
  res.ack.main_status = pending_cmd_.main_status;
  res.ack.backup_status = backup_status;
  res.ack.main_reject_bits = pending_cmd_.main_reject_bits;
  res.ack.backup_reject_bits = backup_reject_bits;
  res.ack.main_state = pending_cmd_.main_state;
  res.ack.backup_state = backup_state;

  const bool both_ok =
      (pending_cmd_.main_status == static_cast<uint8_t>(protocol::CmdV3AckStatus::kAccepted)) &&
      (backup_status == static_cast<uint8_t>(protocol::CmdV3AckStatus::kAccepted));
  res.should_apply_and_commit = both_ok;
  res.ack.overall_status = static_cast<uint8_t>(
      both_ok ? protocol::CmdV3AckStatus::kAccepted : protocol::CmdV3AckStatus::kRejected);

  pending_cmd_.active = false;
  return res;
}

DualDecisionResult MainDualCmdCoordinator::onBackupDecision(uint32_t session_id,
                                                            uint8_t backup_status,
                                                            uint16_t backup_reject_bits,
                                                            uint8_t backup_state) {
  DualDecisionResult empty;
  if (!pending_cmd_.active || pending_cmd_.session_id != session_id) {
    return empty;
  }
  return finalize(backup_status, backup_reject_bits, backup_state);
}

DualDecisionResult MainDualCmdCoordinator::pollTimeout(uint32_t now_ms) {
  if (pending_chal_.active && elapsedMs(now_ms, pending_chal_.started_ms) >= timeout_ms_) {
    pending_chal_.active = false;
  }
  if (pending_cmd_.active && elapsedMs(now_ms, pending_cmd_.started_ms) >= timeout_ms_) {
    return finalize(static_cast<uint8_t>(protocol::CmdV3AckStatus::kTimeout),
                    protocol::kCmdV3RejectPeerTimeout,
                    0);
  }
  return DualDecisionResult();
}

BackupTwoPhaseCommit::BackupTwoPhaseCommit(uint32_t timeout_ms)
    : timeout_ms_(timeout_ms) {}

void BackupTwoPhaseCommit::reset() {
  active_ = false;
  session_id_ = 0;
  cmd_code_ = 0;
  approved_ms_ = 0;
}

void BackupTwoPhaseCommit::stageApproved(uint32_t session_id,
                                         uint8_t cmd_code,
                                         uint32_t now_ms) {
  active_ = true;
  session_id_ = session_id;
  cmd_code_ = cmd_code;
  approved_ms_ = now_ms;
}

bool BackupTwoPhaseCommit::consumeCommit(uint32_t session_id,
                                         uint8_t cmd_code,
                                         uint32_t now_ms) {
  if (!active_) {
    return false;
  }
  const bool match = (session_id == session_id_) &&
                     (cmd_code == cmd_code_) &&
                     (elapsedMs(now_ms, approved_ms_) <= timeout_ms_);
  active_ = false;
  return match;
}

void BackupTwoPhaseCommit::pollTimeout(uint32_t now_ms) {
  if (active_ && elapsedMs(now_ms, approved_ms_) > timeout_ms_) {
    active_ = false;
  }
}

}  // namespace core
}  // namespace rocket
