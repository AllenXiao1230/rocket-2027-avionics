#include "attestation/attestation_manager.h"

#include <CommandV3Generated.h>

namespace rocket {
namespace core {

AttestationManager::AttestationManager(const MissionConfigIdentity &expected)
    : expected_(expected) {
  reset();
}

void AttestationManager::reset() {
  main_gnss_ok_ = false;
  backup_gnss_ok_ = false;
  gnss_cfg_mismatch_ = false;
  gnss_locked_ = false;
  fresh_auth_required_ = false;
}

void AttestationManager::setMainGnssQualified(bool qualified, uint8_t observed_cfg_id) {
  if (gnss_locked_) {
    return;
  }
  const bool match = (observed_cfg_id == expected_.gnss_expected_cfg_id);
  main_gnss_ok_ = qualified && match;
  if (qualified && !match) {
    gnss_cfg_mismatch_ = true;
  }
}

void AttestationManager::setBackupGnssQualified(bool qualified, uint8_t observed_cfg_id) {
  if (gnss_locked_) {
    return;
  }
  const bool match = (observed_cfg_id == expected_.gnss_expected_cfg_id);
  backup_gnss_ok_ = qualified && match;
  if (qualified && !match) {
    gnss_cfg_mismatch_ = true;
  }
}

void AttestationManager::onInhibitFault() {
  // ADR-0040: require fresh authorization after any inhibit inconsistency.
  fresh_auth_required_ = true;
}

void AttestationManager::clearFreshAuthAfterNewSession() {
  fresh_auth_required_ = false;
}

void AttestationManager::clearGnssMismatch() {
  if (!gnss_locked_) {
    gnss_cfg_mismatch_ = false;
  }
}

void AttestationManager::lockForArmed() {
  // ADR-0032: lock shared GNSS configuration upon entering ARMED.
  gnss_locked_ = true;
}

uint8_t AttestationManager::gnssQualFlags() const {
  uint8_t flags = 0;
  if (main_gnss_ok_) {
    flags |= protocol::kV3GnssQualMainQualified;
  }
  if (backup_gnss_ok_) {
    flags |= protocol::kV3GnssQualBackupQualified;
  }
  if (gnss_cfg_mismatch_) {
    flags |= protocol::kV3GnssQualCfgMismatch;
  }
  if (gnss_locked_) {
    flags |= protocol::kV3GnssQualLocked;
  }
  return flags;
}

PreArmGateResult AttestationManager::evaluatePreArm(const PreArmGateInputs &in) const {
  PreArmGateResult res;
  if (!in.main_battery_ready) {
    // No free Command v3 reject bit. The heartbeat carries BatteryNotReady.
    res.reject_bits |= protocol::kCmdV3RejectFlightPhaseForbidden;
  }
  if (!in.main_physical_safe_high || !in.backup_physical_safe_high) {
    res.reject_bits |= protocol::kCmdV3RejectPhysicalInhibitMismatch;
  }
  if (!in.main_config_valid || !in.backup_config_valid || !in.peer_cfg_match) {
    res.reject_bits |= protocol::kCmdV3RejectConfigMismatch;
  }
  if (!in.peer_fresh) {
    res.reject_bits |= protocol::kCmdV3RejectPeerTimeout;
  }
  if (!in.main_gnss_qualified || !in.backup_gnss_qualified ||
      !in.peer_gnss_match || gnss_cfg_mismatch_) {
    res.reject_bits |= protocol::kCmdV3RejectGnssUnqualified;
  }
  // 2026-12-30 decision (avionics#25): ESP-NOW stays active during ARMED until LAUNCH_CONFIRMED.
  if (fresh_auth_required_) {
    res.reject_bits |= protocol::kCmdV3RejectFreshAuthRequired;
  }
  if (!in.dual_acceptance_valid) {
    res.reject_bits |= protocol::kCmdV3RejectBadSession;
  }
  res.permitted = (res.reject_bits == 0u);
  return res;
}

}  // namespace core
}  // namespace rocket
