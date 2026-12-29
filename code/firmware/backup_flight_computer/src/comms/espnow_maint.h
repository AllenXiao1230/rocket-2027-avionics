#pragma once

#include <stdint.h>

namespace rocket {
namespace comms {

struct MaintSnapshot {
  uint8_t fc_id = 0;
  uint8_t flight_state = 0;
  uint16_t fault_flags = 0;
  uint16_t inhibit_bits = 0;
  uint16_t battery_mv = 0;
  uint8_t gnss_qual_flags = 0;
  uint8_t cal_status = 0;
  uint32_t uptime_ms = 0;
};

// Ground-only READ-ONLY ESP-NOW maintenance endpoint (ADR-0023).
class EspNowMaint {
 public:
  bool begin();
  void hardDisable();
  void updateSnapshot(const MaintSnapshot &snap);
  void poll();
  bool isActive() const { return active_; }

 private:
  bool active_ = false;
};

}  // namespace comms
}  // namespace rocket
