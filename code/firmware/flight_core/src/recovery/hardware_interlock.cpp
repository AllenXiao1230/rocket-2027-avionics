#include "recovery/hardware_interlock.h"

namespace rocket {
namespace core {

uint16_t HardwareInterlock::evaluate(const InterlockInputs &in) const {
  uint16_t mask = 0;

  // Compile-time 3-tier safety isolation (NO runtime bypass for ObserveOnly).
#if defined(BUILD_SAFETY_FLIGHT_LIVE)
  if (in.flight_state == FlightState::kTest) {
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

  if (!in.physical_safe_high) {
    mask |= protocol::kV3InhibitPhysicalSafeAsserted;
  }
  if (!in.peer_inhibit_consistent) {
    mask |= protocol::kV3InhibitPeerInhibitMismatch;
  }
  if (!in.config_matched) {
    mask |= protocol::kV3InhibitConfigMismatch;
  }
  if (!in.gnss_qualified) {
    mask |= protocol::kV3InhibitGnssUnqualified;
  }
  if (!in.espnow_disabled) {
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
  if (!in.battery_ready) {
    mask |= protocol::kV3InhibitBatteryNotReady;
  }
  return mask;
}

bool HardwareInterlock::permitsActuation(const InterlockInputs &in) const {
  return evaluate(in) == 0u;
}

}  // namespace core
}  // namespace rocket
