#pragma once

#include <HardwareSerial.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

// Strictly RX-only UBX-NAV-PVT parser for Backup U15 (TX pin hard-forced to -1).
class MaxM10sUbxRxOnlyDriver {
 public:
  explicit MaxM10sUbxRxOnlyDriver(HardwareSerial &serial);

  void begin(int rx_pin, uint32_t baud);
  void poll(uint32_t now_ms);

  bool latestSample(uint32_t now_ms, core::GnssSample *out) const;
  bool latestUtc(uint32_t *out_unix_s) const;
  // Qualified once continuous ~10 Hz UBX-NAV-PVT stream is observed cleanly.
  bool streamQualified(uint32_t now_ms) const;

 private:
  void feedByte(uint8_t b, uint32_t now_ms);
  void handleNavPvt(const uint8_t *payload, uint16_t len, uint32_t now_ms);
  static uint32_t civilToUnix(uint16_t year, uint8_t month, uint8_t day,
                              uint8_t hour, uint8_t minute, uint8_t second);

  HardwareSerial &serial_;
  enum class ParseState : uint8_t {
    kSync1, kSync2, kClass, kId, kLen1, kLen2, kPayload, kCkA, kCkB
  };
  ParseState state_ = ParseState::kSync1;
  uint8_t msg_class_ = 0;
  uint8_t msg_id_ = 0;
  uint16_t msg_len_ = 0;
  uint16_t pos_ = 0;
  uint8_t ck_a_ = 0;
  uint8_t ck_b_ = 0;
  uint8_t rx_ck_a_ = 0;
  uint8_t payload_[128] = {0};

  core::GnssSample sample_;
  bool have_sample_ = false;
  uint32_t last_pvt_ms_ = 0;
  uint32_t utc_unix_s_ = 0;
  bool utc_valid_ = false;
  uint32_t valid_pvt_count_ = 0;
  uint8_t consecutive_10hz_intervals_ = 0;
};

}  // namespace drivers
}  // namespace rocket
