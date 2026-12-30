#pragma once

#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace core {

// Stateful Main Failure Model & symmetric Peer Embedded Summary evaluator:
//   - Distinguishes PEER_STALE (UART timeout) from CONFIG_MISMATCH_LATCH (ADR-0070).
//   - Mismatch latches on first post-ARM mismatch and never auto-clears (ADR-0069).
//   - Invalid local config disqualifies Backup from Recovery-Capable (ADR-0066).
//   - Grants kBackupTakeover ONLY when Backup is Recovery-Capable, armed/in-flight,
//     and Main exhibits confirmed failure evidence.

struct PeerEvaluatorConfig {
  uint32_t stale_timeout_ms = 500;
  uint32_t takeover_stale_ms = 1000;
};

struct LocalEvalContext {
  uint32_t now_ms = 0;
  FcId local_fc_id = FcId::kMain;
  FlightState local_state = FlightState::kSafe;
  bool local_config_valid = true;
  bool local_recovery_capable = true;
  uint16_t local_cfg_rev = 0;
  uint32_t local_manifest_hash32 = 0;
  uint8_t local_gnss_expected_cfg_id = 0;
};

class PeerEvaluator {
 public:
  explicit PeerEvaluator(const PeerEvaluatorConfig &config = PeerEvaluatorConfig());

  void reset();
  void onPeerFrame(const PeerStatusData &data);
  EvaluatedPeerSummary evaluate(const LocalEvalContext &ctx);
  AuthorityState authorityState(const LocalEvalContext &ctx);
  bool mismatchLatched() const { return mismatch_latched_; }
  bool takeoverLatched() const { return takeover_latched_; }
  void restoreLatches(bool mismatch_latched, bool takeover_latched);

 private:
  PeerEvaluatorConfig config_;
  PeerStatusData latest_;
  bool have_peer_ = false;
  bool mismatch_latched_ = false;
  bool takeover_latched_ = false;
};

}  // namespace core
}  // namespace rocket
