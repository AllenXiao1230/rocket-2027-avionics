#pragma once

#include <stddef.h>
#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace storage {

struct FlightCheckpointData {
  uint8_t boot_session_id = 0;
  bool active = false;
  core::FlightState flight_state = core::FlightState::kSafe;
  bool liftoff_confirmed = false;
  bool altitude_zero_valid = false;
  float altitude_zero_m = 0.0f;
  uint32_t flight_elapsed_ms = 0;
  bool drogue_locked_out = false;
  bool mismatch_latched = false;
  bool takeover_latched = false;
};

// RTC_NOINIT_ATTR + NVS Preferences 1 Hz flight-state checkpoint for brownout recovery.
class FlightCheckpointStore {
 public:
  explicit FlightCheckpointStore(const char *nvs_namespace);

  uint8_t allocateNextBootSession();
  bool loadActive(FlightCheckpointData *out);
  void saveRtcOnly(const FlightCheckpointData &data);
  void flushNvs();
  void save(const FlightCheckpointData &data);
  void clear();

 private:
  static uint32_t computeChecksum(const uint8_t *data, size_t len);
  const char *nvs_namespace_;
};

}  // namespace storage
}  // namespace rocket
