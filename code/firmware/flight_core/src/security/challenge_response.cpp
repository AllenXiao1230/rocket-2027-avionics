#include "security/challenge_response.h"

#include <string.h>

#include <CryptoSha256.h>

namespace rocket {
namespace core {

ChallengeManager::ChallengeManager(const uint8_t *psk, size_t psk_len) {
  setPsk(psk, psk_len);
  next_counter_ = 1;
}

void ChallengeManager::setPsk(const uint8_t *psk, size_t psk_len) {
  memset(psk_, 0, sizeof(psk_));
  if (psk != nullptr && psk_len >= 16) {
    psk_len_ = psk_len <= sizeof(psk_) ? psk_len : sizeof(psk_);
    memcpy(psk_, psk, psk_len_);
  } else {
    psk_len_ = 0;
  }
  session_ = ChallengeSession();
}

void ChallengeManager::reset() {
  session_ = ChallengeSession();
  next_counter_ = 1;
  last_session_id_ = 0;
  last_verified_counter_ = 0;
}

void ChallengeManager::invalidate() {
  session_.active = false;
}

bool ChallengeManager::issueChallenge(uint32_t now_ms,
                                      uint32_t session_id,
                                      uint8_t source_id,
                                      uint8_t cmd_code,
                                      const uint8_t main_nonce[8],
                                      const uint8_t backup_nonce[8],
                                      uint16_t ttl_ms,
                                      protocol::ChallengeRespV3 *out_resp) {
  if (psk_len_ < 16 || main_nonce == nullptr || backup_nonce == nullptr ||
      out_resp == nullptr || ttl_ms == 0) {
    return false;
  }
  const uint32_t counter = next_counter_++;
  return issueChallengeWithCounter(now_ms,
                                   session_id,
                                   counter,
                                   source_id,
                                   cmd_code,
                                   main_nonce,
                                   backup_nonce,
                                   ttl_ms,
                                   out_resp);
}

bool ChallengeManager::issueChallengeWithCounter(uint32_t now_ms,
                                                 uint32_t session_id,
                                                 uint32_t session_counter,
                                                 uint8_t source_id,
                                                 uint8_t cmd_code,
                                                 const uint8_t main_nonce[8],
                                                 const uint8_t backup_nonce[8],
                                                 uint16_t ttl_ms,
                                                 protocol::ChallengeRespV3 *out_resp) {
  if (psk_len_ < 16 || main_nonce == nullptr || backup_nonce == nullptr ||
      out_resp == nullptr || ttl_ms == 0 || session_counter == 0) {
    return false;
  }
  if (session_id == last_session_id_ && session_counter <= last_verified_counter_) {
    return false;
  }
  if (session_counter >= next_counter_) {
    next_counter_ = session_counter + 1u;
  }
  session_.active = true;
  session_.session_id = session_id;
  session_.session_counter = session_counter;
  session_.cmd_code = cmd_code;
  session_.source_id = source_id;
  memcpy(session_.main_nonce, main_nonce, 8);
  memcpy(session_.backup_nonce, backup_nonce, 8);
  session_.issued_ms = now_ms;
  session_.ttl_ms = ttl_ms;

  out_resp->source_id = source_id;
  out_resp->status = static_cast<uint8_t>(protocol::CmdV3AckStatus::kAccepted);
  out_resp->cmd_code = cmd_code;
  out_resp->session_id = session_.session_id;
  memcpy(out_resp->main_nonce, session_.main_nonce, 8);
  memcpy(out_resp->backup_nonce, session_.backup_nonce, 8);
  out_resp->session_counter = session_.session_counter;
  out_resp->ttl_ms = session_.ttl_ms;
  return true;
}

uint16_t ChallengeManager::verifyAndConsume(uint32_t now_ms, const protocol::SignedCmdV3 &cmd) {
  if (psk_len_ < 16) {
    return protocol::kCmdV3RejectBadMac;
  }
  if (!session_.active) {
    return protocol::kCmdV3RejectBadSession;
  }
  // Consume unconditionally (one-time challenge prevents replay).
  const ChallengeSession snap = session_;
  session_.active = false;

  if (cmd.session_id != snap.session_id ||
      cmd.cmd_code != snap.cmd_code ||
      cmd.source_id != snap.source_id) {
    return protocol::kCmdV3RejectBadSession;
  }
  if (cmd.session_counter != snap.session_counter) {
    return protocol::kCmdV3RejectReplayCounter;
  }
  if (elapsedMs(now_ms, snap.issued_ms) > snap.ttl_ms) {
    return protocol::kCmdV3RejectExpiredTtl;
  }

  uint8_t expected_mac[8];
  protocol::computeCommandMac64(psk_,
                                psk_len_,
                                snap.session_id,
                                snap.main_nonce,
                                snap.backup_nonce,
                                snap.session_counter,
                                cmd.source_id,
                                cmd.cmd_code,
                                cmd.param0,
                                cmd.param1,
                                expected_mac);
  if (!protocol::constantTimeEqual(expected_mac, cmd.mac64, 8)) {
    return protocol::kCmdV3RejectBadMac;
  }
  last_session_id_ = snap.session_id;
  last_verified_counter_ = snap.session_counter;
  return 0u;
}

CommandDecision CommandRouter::checkPermission(const protocol::SignedCmdV3 &cmd,
                                               const CommandRouteContext &ctx) {
  CommandDecision d;

  // ADR-0016: hard close command window upon liftoff.
  if (ctx.flight_state == FlightState::kAscent ||
      ctx.flight_state == FlightState::kApogee ||
      ctx.flight_state == FlightState::kDescent ||
      ctx.flight_state == FlightState::kLanded) {
    d.reject_bits |= protocol::kCmdV3RejectPostLaunchLocked;
    return d;
  }

  const auto tr = static_cast<protocol::CmdV3Transport>(cmd.transport);
  const auto cc = static_cast<protocol::CmdV3CmdCode>(cmd.cmd_code);

  switch (cc) {
    case protocol::CmdV3CmdCode::kArmRequest:
      if (tr != protocol::CmdV3Transport::kUsbUart &&
          tr != protocol::CmdV3Transport::kLoraPad) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
      if (ctx.flight_state != FlightState::kReady) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      // 2026-12-30 decision (avionics#25): ESP-NOW remains active through ARMED until LAUNCH_CONFIRMED.
      break;

    case protocol::CmdV3CmdCode::kDisarmRequest:
      if (tr != protocol::CmdV3Transport::kUsbUart &&
          tr != protocol::CmdV3Transport::kLoraPad &&
          tr != protocol::CmdV3Transport::kEspnowMaint) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
      if (ctx.flight_state != FlightState::kArmed &&
          ctx.flight_state != FlightState::kReady) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      break;

    case protocol::CmdV3CmdCode::kGroundTestEnter:
    case protocol::CmdV3CmdCode::kGroundTestExit:
    case protocol::CmdV3CmdCode::kGroundTestActuate:
      if (tr != protocol::CmdV3Transport::kUsbUart &&
          tr != protocol::CmdV3Transport::kLoraPad) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
#if !defined(BUILD_SAFETY_GROUND_TEST)
      d.reject_bits |= protocol::kCmdV3RejectSafetyBuildLocked;
#endif
      if (cc == protocol::CmdV3CmdCode::kGroundTestEnter &&
          ctx.flight_state != FlightState::kSafe) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      if ((cc == protocol::CmdV3CmdCode::kGroundTestActuate ||
           cc == protocol::CmdV3CmdCode::kGroundTestExit) &&
          ctx.flight_state != FlightState::kTest) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      break;

    case protocol::CmdV3CmdCode::kGnssConfigWrite:
      // ADR-0041: strictly Wired USB-UART + SAFE + physical inhibit.
      if (tr != protocol::CmdV3Transport::kUsbUart) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
      if (ctx.flight_state != FlightState::kSafe) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      if (!ctx.physical_safe_low) {
        d.reject_bits |= protocol::kCmdV3RejectPhysicalInhibitMismatch;
      }
      break;

    case protocol::CmdV3CmdCode::kRtcSync:
      if (tr != protocol::CmdV3Transport::kUsbUart &&
          tr != protocol::CmdV3Transport::kLoraPad) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
      if (ctx.flight_state != FlightState::kSafe &&
          ctx.flight_state != FlightState::kReady) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      if (cmd.param0 < 1704067200u || cmd.param0 > 4102444800u) {
        d.reject_bits |= protocol::kCmdV3RejectInvalidParam;
      }
      break;

    case protocol::CmdV3CmdCode::kMaintDiagPeek:
    case protocol::CmdV3CmdCode::kCalRead:
      // ADR-0023: ground-only maintenance link diagnostics.
      if (tr != protocol::CmdV3Transport::kUsbUart &&
          tr != protocol::CmdV3Transport::kEspnowMaint) {
        d.reject_bits |= protocol::kCmdV3RejectTransportForbidden;
      }
      if (ctx.flight_state != FlightState::kSafe &&
          ctx.flight_state != FlightState::kReady &&
          ctx.flight_state != FlightState::kArmed &&
          ctx.flight_state != FlightState::kTest) {
        d.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
      }
      break;

    default:
      d.reject_bits |= protocol::kCmdV3RejectInvalidParam;
      break;
  }

  d.accepted = (d.reject_bits == 0u);
  return d;
}

}  // namespace core
}  // namespace rocket
