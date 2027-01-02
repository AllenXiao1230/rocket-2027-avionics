#pragma once

#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace core {

struct InterlockInputs {
  FlightState flight_state = FlightState::kSafe;
  bool software_armed = false;
  bool physical_safe_high = false;     // HIGH = key removed / armable
  bool ground_test_session_active = false;
  bool peer_inhibit_consistent = false;
  bool config_matched = false;
  bool gnss_qualified = false;
  bool espnow_disabled = true;
  bool fresh_auth_required = false;
  bool fatal_fault = false;
  bool channel_locked_out = false;
  bool battery_ready = true;
  bool has_recovery_authority = false;  // Local channel eligibility, never a peer command.
  bool liftoff_confirmed = false;
  bool allow_autonomous_inflight_recovery = false;
};

class HardwareInterlock {
 public:
  uint16_t evaluate(const InterlockInputs &in) const;
  bool permitsActuation(const InterlockInputs &in) const;
};

}  // namespace core
}  // namespace rocket
