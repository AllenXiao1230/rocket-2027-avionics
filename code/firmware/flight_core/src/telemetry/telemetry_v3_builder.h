#pragma once

#include <stddef.h>
#include <stdint.h>

#include <TelemetryV3.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace core {

class TelemetryV3Builder {
 public:
  TelemetryV3Builder() = default;

  void reset();
  bool build(const TelemetryV3Sample &sample,
             protocol::TelemetryV3Fields *out_fields) const;
  bool encodeNext(const TelemetryV3Sample &sample,
                  uint8_t *out_frame,
                  size_t out_len);

  uint32_t sequence() const { return sequence_; }

 private:
  static int16_t clampI16(float value);
  uint32_t sequence_ = 0;
};

struct LoRaSlotAction {
  bool tx_due = false;
  bool rx_window_allowed = false;
  uint32_t rx_window_ms = 0;
};

// 5 Hz (200 ms) single-packet LoRa scheduler for 104-byte Telemetry v3.
// SF8 / 500 kHz airtime = 79.49 ms -> reserves 120 ms pad RX window in SAFE/READY/TEST.
// Post-launch (ASCENT..LANDED) hard-disables the RX window (ADR-0016).
class LoRaScheduler {
 public:
  static constexpr uint32_t kPeriodMs = 200;
  static constexpr uint32_t kTxGuardMs = 82;  // 79.49 ms airtime + margin

  void reset();
  LoRaSlotAction poll(uint32_t now_ms, FlightState flight_state);

 private:
  bool started_ = false;
  uint32_t last_tx_ms_ = 0;
};

}  // namespace core
}  // namespace rocket
