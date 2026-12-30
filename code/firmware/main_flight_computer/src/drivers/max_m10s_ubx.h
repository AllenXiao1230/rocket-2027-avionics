#pragma once

#include <HardwareSerial.h>
#include <stdint.h>

#include "model/flight_types.h"
#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

// Non-blocking UBX-NAV-PVT parser + SAFE-gated configuration writer for MAX-M10S.
// Net polarity verified on main_Rev2: U4.2 TXD -> GPIO48 (ESP RX), U4.3 RXD <- GPIO47 (ESP TX).
class MaxM10sUbxDriver {
 public:
  explicit MaxM10sUbxDriver(HardwareSerial &serial);

  void begin(int rx_pin, int tx_pin, uint32_t baud);
  void poll(uint32_t now_ms);

  bool latestSample(uint32_t now_ms, core::GnssSample *out) const;
  bool latestUtc(uint32_t *out_unix_s) const;
  bool isQualified() const { return qualified_; }
  uint8_t observedCfgId() const { return observed_cfg_id_; }
  uint32_t navPvtCount() const { return pvt_count_; }

  // Strictly refuses to transmit any byte unless state == kSafe && physical_safe_low && !gnss_locked (ADR-0041).
  bool configureSafeMode(core::FlightState state,
                         bool physical_safe_low,
                         bool gnss_locked,
                         uint8_t expected_cfg_id);

  // Read-only UBX-CFG-VALGET check at boot (strictly gated on SAFE + physical_safe_low).
  // Notes: Factory MAX-M10S defaults to 9600 bps; keep host/Backup RX baud aligned
  // when provisioning CFG-UART1-BAUDRATE = 115200.
  bool verifyConfigReadOnly(core::FlightState state,
                            bool physical_safe_low,
                            uint8_t expected_cfg_id);

  uint32_t observedBaudrate() const { return observed_baud_; }

 private:
  void feedByte(uint8_t b, uint32_t now_ms);
  void handleMessage(uint8_t msg_class, uint8_t msg_id, const uint8_t *payload, uint16_t len, uint32_t now_ms);
  void sendUbx(uint8_t msg_class, uint8_t msg_id, const uint8_t *payload, uint16_t len);

  HardwareSerial &serial_;

  enum class ParseState : uint8_t {
    kSync1,
    kSync2,
    kClass,
    kId,
    kLen1,
    kLen2,
    kPayload,
    kCkA,
    kCkB,
  };

  ParseState parse_state_ = ParseState::kSync1;
  uint8_t msg_class_ = 0;
  uint8_t msg_id_ = 0;
  uint16_t msg_len_ = 0;
  uint16_t payload_pos_ = 0;
  uint8_t ck_a_ = 0;
  uint8_t ck_b_ = 0;
  uint8_t rx_ck_a_ = 0;
  uint8_t payload_[128] = {0};

  core::GnssSample sample_;
  bool have_sample_ = false;
  uint32_t last_pvt_ms_ = 0;
  uint32_t utc_unix_s_ = 0;
  bool utc_valid_ = false;
  uint32_t pvt_count_ = 0;

  bool ack_pending_ = false;
  bool ack_received_ = false;
  bool ack_ok_ = false;
  bool valget_ok_ = false;
  bool qualified_ = false;
  uint8_t observed_cfg_id_ = 0;
  uint32_t observed_baud_ = 0;
};

}  // namespace drivers
}  // namespace rocket
