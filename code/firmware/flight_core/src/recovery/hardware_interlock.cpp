#include "recovery/hardware_interlock.h"

namespace rocket {
namespace core {

uint16_t HardwareInterlock::evaluate(const InterlockInputs &in) const {
  uint16_t mask = 0;

  // Compile-time 3-tier safety isolation (NO runtime bypass for ObserveOnly).
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  if (in.flight_state != FlightState::kApogee && in.flight_state != FlightState::kDescent) {
    mask |= protocol::kV3InhibitGroundTestOnly;
  }
  if (!in.software_armed) {
    mask |= protocol::kV3InhibitSoftwareNotArmed;
  }
#elif defined(BUILD_SAFETY_GROUND_TEST)
  if (in.flight_state != FlightState::kTest || !in.ground_test_session_active) {
    mask |= protocol::kV3InhibitGroundTestOnly;
  }
#else
  // Default: BUILD_SAFETY_OBSERVE_ONLY — ALWAYS inhibited.
  mask |= protocol::kV3InhibitObserveOnlyBuild;
#endif

  const bool in_flight =
      in.flight_state == FlightState::kAscent ||
      in.flight_state == FlightState::kApogee ||
      in.flight_state == FlightState::kDescent;
  const bool autonomous_inflight =
      in.allow_autonomous_inflight_recovery && in_flight;

  if (!in.physical_safe_high) {
    mask |= protocol::kV3InhibitPhysicalSafeAsserted;
  }
  if (!autonomous_inflight && !in.peer_inhibit_consistent) {
    mask |= protocol::kV3InhibitPeerInhibitMismatch;
  }
  if (!autonomous_inflight && !in.config_matched) {
    mask |= protocol::kV3InhibitConfigMismatch;
  }
  if (!autonomous_inflight && !in.gnss_qualified) {
    mask |= protocol::kV3InhibitGnssUnqualified;
  }
  if (!in.has_recovery_authority) {
    // Local capability only. Peer takeover is diagnostic for the two drogue paths.
    mask |= protocol::kV3InhibitPeerInhibitMismatch;
  }
  if ((in.liftoff_confirmed || in_flight) && !in.espnow_disabled) {
    // 2026-12-30 decision (avionics#25): ESP-NOW stays active through ARMED, hard-off on LAUNCH_CONFIRMED.
    mask |= protocol::kV3InhibitEspnowActive;
  }
  if (in.fresh_auth_required) {
    mask |= protocol::kV3InhibitFreshAuthRequired;
  }
  if (in.fatal_fault) {
    mask |= protocol::kV3InhibitFatalFault;
  }
  if (in.channel_locked_out) {
    mask |= protocol::kV3InhibitChannelLockedOut;
  }
  // Before positive launch confirmation (including a pad bump), stay fail-closed.
  // The Main pack measurement does not represent either recovery supply.
  if (!in.battery_ready && !(autonomous_inflight && in.liftoff_confirmed)) {
    mask |= protocol::kV3InhibitBatteryNotReady;
  }
  return mask;
}

bool HardwareInterlock::permitsActuation(const InterlockInputs &in) const {
  return evaluate(in) == 0u;
}

}  // namespace core
}  // namespace rocket
