#pragma once

#include <stdint.h>

#include <CommandV3.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct PendingChallengeState {
  bool active = false;
  uint32_t session_id = 0;
  uint32_t started_ms = 0;
  protocol::CmdV3Transport transport = protocol::CmdV3Transport::kUnknown;
  protocol::ChallengeReqV3 req;
  uint8_t main_nonce[8] = {0};
};

struct PendingSignedCmdState {
  bool active = false;
  uint32_t session_id = 0;
  uint32_t started_ms = 0;
  protocol::CmdV3Transport transport = protocol::CmdV3Transport::kUnknown;
  protocol::SignedCmdV3 cmd;
  uint8_t main_status = static_cast<uint8_t>(protocol::CmdV3AckStatus::kRejected);
  uint16_t main_reject_bits = 0;
  uint8_t main_state = static_cast<uint8_t>(FlightState::kSafe);
};

struct DualDecisionResult {
  bool valid = false;
  bool should_apply_and_commit = false;
  protocol::CmdV3Transport transport = protocol::CmdV3Transport::kUnknown;
  protocol::SignedCmdV3 cmd;
  protocol::DualAckV3 ack;
};

// Pure C++17 Two-Phase Commit coordinator for Main Flight Computer (U1).
class MainDualCmdCoordinator {
 public:
  static constexpr uint32_t kDefaultTimeoutMs = 500;

  explicit MainDualCmdCoordinator(uint32_t timeout_ms = kDefaultTimeoutMs);

  void reset();
  void beginChallenge(uint32_t session_id,
                      uint32_t now_ms,
                      protocol::CmdV3Transport transport,
                      const protocol::ChallengeReqV3 &req,
                      const uint8_t main_nonce[8]);

  bool onBackupNonce(uint32_t session_id, PendingChallengeState *out_challenge);

  void beginSignedCmd(uint32_t session_id,
                      uint32_t now_ms,
                      protocol::CmdV3Transport transport,
                      const protocol::SignedCmdV3 &cmd,
                      uint16_t main_reject_bits,
                      FlightState main_state);

  DualDecisionResult onBackupDecision(uint32_t session_id,
                                      uint8_t backup_status,
                                      uint16_t backup_reject_bits,
                                      uint8_t backup_state);

  // Expires pending challenge / signed-command transactions past timeout_ms.
  // Returns a valid DualDecisionResult with kTimeout if a signed command timed out.
  DualDecisionResult pollTimeout(uint32_t now_ms);

  bool hasPendingChallenge() const { return pending_chal_.active; }
  bool hasPendingCmd() const { return pending_cmd_.active; }

 private:
  DualDecisionResult finalize(uint8_t backup_status,
                              uint16_t backup_reject_bits,
                              uint8_t backup_state);

  uint32_t timeout_ms_;
  PendingChallengeState pending_chal_;
  PendingSignedCmdState pending_cmd_;
};

// Pure C++17 Two-Phase Commit staging guard for Backup Flight Computer (U15).
class BackupTwoPhaseCommit {
 public:
  static constexpr uint32_t kDefaultTimeoutMs = 500;

  explicit BackupTwoPhaseCommit(uint32_t timeout_ms = kDefaultTimeoutMs);

  void reset();
  void stageApproved(uint32_t session_id, uint8_t cmd_code, uint32_t now_ms);
  bool consumeCommit(uint32_t session_id, uint8_t cmd_code, uint32_t now_ms);
  void pollTimeout(uint32_t now_ms);
  bool hasPending() const { return active_; }

 private:
  uint32_t timeout_ms_;
  bool active_ = false;
  uint32_t session_id_ = 0;
  uint8_t cmd_code_ = 0;
  uint32_t approved_ms_ = 0;
};

}  // namespace core
}  // namespace rocket
