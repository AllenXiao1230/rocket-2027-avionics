#include "flight/peer_evaluator.h"

namespace rocket {
namespace core {

PeerEvaluator::PeerEvaluator(const PeerEvaluatorConfig &config)
    : config_(config) {
  reset();
}

void PeerEvaluator::reset() {
  latest_ = PeerStatusData();
  have_peer_ = false;
  mismatch_latched_ = false;
  takeover_latched_ = false;
}

void PeerEvaluator::restoreLatches(bool mismatch_latched, bool takeover_latched) {
  mismatch_latched_ = mismatch_latched;
  takeover_latched_ = takeover_latched;
}

void PeerEvaluator::onPeerFrame(const PeerStatusData &data) {
  if (!data.valid) {
    return;
  }
  latest_ = data;
  have_peer_ = true;
}

EvaluatedPeerSummary PeerEvaluator::evaluate(const LocalEvalContext &ctx) {
  EvaluatedPeerSummary out;
  out.present = have_peer_;
  if (!have_peer_) {
    out.fresh = false;
    out.peer_stale = true;
    out.age_ms = 0xFFFFFFFFu;
    return out;
  }

  // Guard against cross-core millis() read skew (Core 0 may timestamp slightly ahead of Core 1).
  const int32_t signed_dt = static_cast<int32_t>(ctx.now_ms - latest_.rx_timestamp_ms);
  out.age_ms = (signed_dt <= 0) ? 0u : static_cast<uint32_t>(signed_dt);
  out.fresh = (out.age_ms <= config_.stale_timeout_ms);
  out.peer_stale = !out.fresh;
  out.fc_id = latest_.fc_id;
  out.authority_state = latest_.authority_state;
  out.flight_state = latest_.flight_state;
  out.drogue_ch_state = latest_.drogue_ch_state;
  out.gnss_qual_flags = latest_.gnss_qual_flags;
  out.boot_id = static_cast<uint8_t>(latest_.boot_session_id & 0x0Fu);
  out.seq_low12 = static_cast<uint16_t>(latest_.sequence & 0x0FFFu);
  out.inhibit_bits = latest_.inhibit_bits;
  out.cfg_rev = latest_.mission_cfg_rev;
  out.fault_flags = latest_.fault_flags;
  out.alt_valid = latest_.alt_valid;
  out.alt_agl_m = latest_.alt_agl_m;
  out.vel_z_valid = latest_.vel_z_valid;
  out.vel_z_mps = latest_.vel_z_mps;
  out.dual_accept = latest_.dual_accept;

  const bool cfg_match =
      ctx.local_config_valid &&
      (latest_.mission_cfg_rev == ctx.local_cfg_rev) &&
      (latest_.manifest_hash32 == ctx.local_manifest_hash32);
  const bool gnss_match =
      ctx.local_config_valid &&
      (latest_.gnss_expected_cfg_id == ctx.local_gnss_expected_cfg_id);
  out.cfg_match = cfg_match;
  out.gnss_match = gnss_match;

  // Latch mismatch once armed/in-flight (ADR-0069); stale alone never sets mismatch (ADR-0070).
  const bool armed_or_flight =
      ctx.local_state == FlightState::kArmed ||
      ctx.local_state == FlightState::kAscent ||
      ctx.local_state == FlightState::kApogee ||
      ctx.local_state == FlightState::kDescent;
  if (armed_or_flight && out.fresh && (!cfg_match || !gnss_match)) {
    mismatch_latched_ = true;
  }
  out.mismatch_latched = mismatch_latched_;
  return out;
}

AuthorityState PeerEvaluator::authorityState(const LocalEvalContext &ctx) {
  if (ctx.local_fc_id == FcId::kMain) {
    return AuthorityState::kMainPrimary;
  }
  // Backup must have valid local configuration to be Recovery-Capable (ADR-0066).
  if (!ctx.local_config_valid || !ctx.local_recovery_capable) {
    return AuthorityState::kNone;
  }
  if (takeover_latched_) {
    return AuthorityState::kBackupTakeover;
  }

  const EvaluatedPeerSummary s = evaluate(ctx);
  const bool in_flight =
      ctx.local_state == FlightState::kAscent ||
      ctx.local_state == FlightState::kApogee ||
      ctx.local_state == FlightState::kDescent;

  if (in_flight) {
    const bool sustained_stale = !have_peer_ || s.age_ms >= config_.takeover_stale_ms;
    const bool main_aborted =
        s.fresh && (s.flight_state == FlightState::kAbort ||
                    (s.fault_flags & protocol::kV3FaultBrownout) != 0);
    // Mismatch alone does NOT trigger takeover; requires failure/stale evidence (ADR-0065).
    if (sustained_stale || main_aborted) {
      takeover_latched_ = true;
      return AuthorityState::kBackupTakeover;
    }
  }
  return AuthorityState::kBackupCo2Standby;
}

}  // namespace core
}  // namespace rocket
