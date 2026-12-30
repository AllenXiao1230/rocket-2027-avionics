#pragma once

#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct MissionConfigIdentity {
  uint16_t mission_cfg_rev = 0;
  uint32_t manifest_hash32 = 0;
  uint8_t gnss_expected_cfg_id = 0;
};

struct PreArmGateInputs {
  bool main_physical_safe_high = false;
  bool backup_physical_safe_high = false;
  bool main_config_valid = false;
  bool backup_config_valid = false;
  bool peer_fresh = false;
  bool peer_cfg_match = false;
  bool peer_gnss_match = false;
  bool main_gnss_qualified = false;
  bool backup_gnss_qualified = false;
  bool espnow_disabled = false;
  bool dual_acceptance_valid = false;
};

struct PreArmGateResult {
  bool permitted = false;
  uint16_t reject_bits = 0;
};

class AttestationManager {
 public:
  explicit AttestationManager(const MissionConfigIdentity &expected);

  void reset();
  const MissionConfigIdentity &expected() const { return expected_; }

  void setMainGnssQualified(bool qualified, uint8_t observed_cfg_id);
  void setBackupGnssQualified(bool qualified, uint8_t observed_cfg_id);
  void onInhibitFault();
  void clearFreshAuthAfterNewSession();
  void clearGnssMismatch();

  void lockForArmed();
  bool isGnssLocked() const { return gnss_locked_; }
  bool freshAuthRequired() const { return fresh_auth_required_; }
  uint8_t gnssQualFlags() const;

  PreArmGateResult evaluatePreArm(const PreArmGateInputs &in) const;

 private:
  MissionConfigIdentity expected_;
  bool main_gnss_ok_ = false;
  bool backup_gnss_ok_ = false;
  bool gnss_cfg_mismatch_ = false;
  bool gnss_locked_ = false;
  bool fresh_auth_required_ = false;
};

}  // namespace core
}  // namespace rocket
