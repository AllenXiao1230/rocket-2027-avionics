#pragma once

#include <atomic>
#include <stddef.h>
#include <stdint.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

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

// Pad/Ground ESP-NOW maintenance & authenticated DISARM endpoint (2026-12-30 avionics#25, rocafarocket#58).
// Locked to Wi-Fi Channel 1 (separated from recovery fuse-cutter Ch 11).
// Never accepts ARM, recovery fire, or GNSS config writes.
// Hard-disabled on LAUNCH_CONFIRMED via lock-free requestHardDisable().
class EspNowMaint {
 public:
  static constexpr uint8_t kWifiChannel = 1;

  bool begin();
  // Lock-free request safe to call from Core 1 real-time flight control task.
  void requestHardDisable();
  void hardDisable();
  void updateSnapshot(const MaintSnapshot &snap);
  void poll();
  bool popCommandFrame(uint8_t *out, size_t cap, size_t *out_len);
  bool sendRawToLastPeer(const uint8_t *data, size_t len);
  bool isActive() const { return active_.load(std::memory_order_acquire); }

 private:
  void ensureMutex();

  SemaphoreHandle_t mutex_ = nullptr;
  portMUX_TYPE init_mux_ = portMUX_INITIALIZER_UNLOCKED;
  std::atomic<bool> active_{false};
  std::atomic<bool> disable_requested_{false};
};

}  // namespace comms
}  // namespace rocket
