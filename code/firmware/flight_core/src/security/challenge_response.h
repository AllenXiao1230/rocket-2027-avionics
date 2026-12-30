#pragma once

#include <stddef.h>
#include <stdint.h>

#include <CommandV3.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct ChallengeSession {
  bool active = false;
  uint32_t session_id = 0;
  uint32_t session_counter = 0;
  uint8_t cmd_code = 0;
  uint8_t source_id = 0;
  uint8_t main_nonce[8] = {0};
  uint8_t backup_nonce[8] = {0};
  uint32_t issued_ms = 0;
  uint16_t ttl_ms = 10000;
};

struct CommandRouteContext {
  uint32_t now_ms = 0;
  FlightState flight_state = FlightState::kSafe;
  bool physical_safe_low = true;   // True when physical Safe/Arm key is in SAFE
  bool espnow_disabled = true;
};

struct CommandDecision {
  bool accepted = false;
  uint16_t reject_bits = 0;
};

class ChallengeManager {
 public:
  ChallengeManager(const uint8_t *psk, size_t psk_len);

  void reset();
  void setPsk(const uint8_t *psk, size_t psk_len);
  bool hasValidPsk() const { return psk_len_ >= 16; }
  bool issueChallenge(uint32_t now_ms,
                      uint32_t session_id,
                      uint8_t source_id,
                      uint8_t cmd_code,
                      const uint8_t main_nonce[8],
                      const uint8_t backup_nonce[8],
                      uint16_t ttl_ms,
                      protocol::ChallengeRespV3 *out_resp);
  // Accepts Main's authoritative session_counter to prevent permanent desync across UART drops or single-FC reboots.
  bool issueChallengeWithCounter(uint32_t now_ms,
                                 uint32_t session_id,
                                 uint32_t session_counter,
                                 uint8_t source_id,
                                 uint8_t cmd_code,
                                 const uint8_t main_nonce[8],
                                 const uint8_t backup_nonce[8],
                                 uint16_t ttl_ms,
                                 protocol::ChallengeRespV3 *out_resp);

  void invalidate();
  bool hasActiveSession() const { return session_.active; }

  // Verifies session, TTL, one-time counter, and HMAC-SHA256 MAC64.
  // Always consumes the session upon verification attempt (prevents replay).
  uint16_t verifyAndConsume(uint32_t now_ms, const protocol::SignedCmdV3 &cmd);

 private:
  uint8_t psk_[64] = {0};
  size_t psk_len_ = 0;
  uint32_t next_counter_ = 1;
  uint32_t last_session_id_ = 0;
  uint32_t last_verified_counter_ = 0;
  ChallengeSession session_;
};

class CommandRouter {
 public:
  // Enforces transport x flight-state authorization matrix (ADR-0016 / 0023 / 0041).
  static CommandDecision checkPermission(const protocol::SignedCmdV3 &cmd,
                                         const CommandRouteContext &ctx);
};

}  // namespace core
}  // namespace rocket
