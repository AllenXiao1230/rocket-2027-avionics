#pragma once

#include <stdint.h>

#include "recovery/hardware_interlock.h"

namespace rocket {
namespace core {

struct RecoveryOutput {
  ChannelState channel_state = ChannelState::kInhibited;
  bool mosfet_enable = false;
  bool pwm_active = false;
  bool stall_cutoff_triggered = false;
  uint16_t inhibit_bits = 0;
};

struct RecoveryManagerConfig {
  uint32_t servo_stall_cutoff_ms = 1000;  // Hard cutoff preventing DS3218MG burn-out
};

// Manages a single one-shot recovery channel (CO2 #1 on Main, CO2 #2 on Backup).
// Lifecycle: INHIBITED -> AVAILABLE -> REQUESTED -> COMMAND_EXECUTED -> LOCKED_OUT
class RecoveryManager {
 public:
  explicit RecoveryManager(
      const RecoveryManagerConfig &config = RecoveryManagerConfig());

  void reset();
  // Restores locked-out state after brownout so a reboot cannot double-fire.
  void restoreLockedOut();

  RecoveryOutput update(uint32_t now_ms,
                        const InterlockInputs &interlock_in,
                        bool actuation_requested);

  ChannelState channelState() const { return state_; }
  bool isLockedOut() const { return state_ == ChannelState::kLockedOut; }
  bool commandExecuted() const { return command_executed_; }
  // Persist immediately on acceptance, even before the pulse ends.
  bool checkpointLockedOut() const { return command_executed_ || isLockedOut(); }

 private:
  RecoveryManagerConfig config_;
  HardwareInterlock interlock_;
  ChannelState state_ = ChannelState::kInhibited;
  bool command_executed_ = false;
  bool output_active_ = false;
  uint32_t fire_start_ms_ = 0;
};

}  // namespace core
}  // namespace rocket
