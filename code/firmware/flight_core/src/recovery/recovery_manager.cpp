#include "recovery/recovery_manager.h"

namespace rocket {
namespace core {

RecoveryManager::RecoveryManager(const RecoveryManagerConfig &config)
    : config_(config) {
  reset();
}

void RecoveryManager::reset() {
  state_ = ChannelState::kInhibited;
  command_executed_ = false;
  output_active_ = false;
  fire_start_ms_ = 0;
}

void RecoveryManager::restoreLockedOut() {
  state_ = ChannelState::kLockedOut;
  command_executed_ = true;
  output_active_ = false;
  fire_start_ms_ = 0;
}

RecoveryOutput RecoveryManager::update(uint32_t now_ms,
                                       const InterlockInputs &interlock_in,
                                       bool actuation_requested) {
  RecoveryOutput out;
  InterlockInputs eff = interlock_in;
  eff.channel_locked_out = (state_ == ChannelState::kLockedOut);
  out.inhibit_bits = interlock_.evaluate(eff);

  if (state_ == ChannelState::kLockedOut) {
    out.channel_state = ChannelState::kLockedOut;
    out.mosfet_enable = false;
    out.pwm_active = false;
    return out;
  }

  // If currently energizing servo, enforce hard stall-timeout cutoff AND abort-safe interlocks.
  if (state_ == ChannelState::kCommandExecuted && output_active_) {
    constexpr uint16_t kAbortPulseMask =
        protocol::kV3InhibitPhysicalSafeAsserted |
        protocol::kV3InhibitFatalFault |
        protocol::kV3InhibitGroundTestOnly;
    if ((out.inhibit_bits & kAbortPulseMask) != 0u ||
        elapsedMs(now_ms, fire_start_ms_) >= config_.servo_stall_cutoff_ms) {
      const bool stall_expired =
          elapsedMs(now_ms, fire_start_ms_) >= config_.servo_stall_cutoff_ms;
      output_active_ = false;
      state_ = stall_expired ? ChannelState::kLockedOut : ChannelState::kInhibited;
      out.channel_state = state_;
      out.mosfet_enable = false;
      out.pwm_active = false;
      out.stall_cutoff_triggered = stall_expired;
      return out;
    }
#if defined(BUILD_SAFETY_FLIGHT_LIVE) || defined(BUILD_SAFETY_GROUND_TEST)
    out.mosfet_enable = true;
    out.pwm_active = true;
#else
    out.mosfet_enable = false;
    out.pwm_active = false;
#endif
    out.channel_state = ChannelState::kCommandExecuted;
    return out;
  }

  // Never permit output unless compile-time safety tier & all interlocks pass.
  if (out.inhibit_bits != 0u) {
    state_ = ChannelState::kInhibited;
    out.channel_state = ChannelState::kInhibited;
    out.mosfet_enable = false;
    out.pwm_active = false;
    return out;
  }

  // Interlock clear -> channel is AVAILABLE.
  state_ = ChannelState::kAvailable;
  if (actuation_requested) {
    state_ = ChannelState::kRequested;
#if defined(BUILD_SAFETY_FLIGHT_LIVE) || defined(BUILD_SAFETY_GROUND_TEST)
    state_ = ChannelState::kCommandExecuted;
    command_executed_ = true;
    output_active_ = true;
    fire_start_ms_ = now_ms;
    out.mosfet_enable = true;
    out.pwm_active = true;
#else
    // ObserveOnly can never reach live actuation.
    state_ = ChannelState::kInhibited;
    out.mosfet_enable = false;
    out.pwm_active = false;
#endif
  }

  out.channel_state = state_;
  return out;
}

}  // namespace core
}  // namespace rocket
