#include "drivers/max_m10s_ubx_rx_only.h"

#include <Arduino.h>

#include "model/flight_types.h"

namespace rocket {
namespace drivers {

namespace {
constexpr uint8_t kUbxSync1 = 0xB5;
constexpr uint8_t kUbxSync2 = 0x62;
constexpr uint8_t kClassNav = 0x01;
constexpr uint8_t kIdNavPvt = 0x07;
constexpr uint16_t kNavPvtLen = 92;
constexpr uint32_t kStaleTimeoutMs = 1500;

int32_t readLeI32(const uint8_t *p) {
  return static_cast<int32_t>(static_cast<uint32_t>(p[0]) |
                              (static_cast<uint32_t>(p[1]) << 8) |
                              (static_cast<uint32_t>(p[2]) << 16) |
                              (static_cast<uint32_t>(p[3]) << 24));
}

uint16_t readLeU16(const uint8_t *p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

void updateFletcher(uint8_t b, uint8_t *ck_a, uint8_t *ck_b) {
  *ck_a = static_cast<uint8_t>(*ck_a + b);
  *ck_b = static_cast<uint8_t>(*ck_b + *ck_a);
}
}  // namespace

MaxM10sUbxRxOnlyDriver::MaxM10sUbxRxOnlyDriver(HardwareSerial &serial)
    : serial_(serial) {}

void MaxM10sUbxRxOnlyDriver::begin(int rx_pin, uint32_t baud) {
  serial_.setRxBufferSize(1024);
  // HARD RX-ONLY: TX pin forced to -1 so Backup never drives the shared GNSS line.
  serial_.begin(baud, SERIAL_8N1, rx_pin, -1);
  state_ = ParseState::kSync1;
}

uint32_t MaxM10sUbxRxOnlyDriver::civilToUnix(uint16_t year, uint8_t month, uint8_t day,
                                             uint8_t hour, uint8_t minute, uint8_t second) {
  int32_t y = static_cast<int32_t>(year) - (month <= 2 ? 1 : 0);
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const uint32_t yoe = static_cast<uint32_t>(y - era * 400);
  const uint32_t doy = static_cast<uint32_t>(
      (153 * (static_cast<int32_t>(month) + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1);
  const uint32_t doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
  const int64_t days = static_cast<int64_t>(era) * 146097LL + static_cast<int64_t>(doe) - 719468LL;
  if (days < 0) {
    return 0;
  }
  return static_cast<uint32_t>(days) * 86400U +
         static_cast<uint32_t>(hour) * 3600U +
         static_cast<uint32_t>(minute) * 60U +
         static_cast<uint32_t>(second);
}

void MaxM10sUbxRxOnlyDriver::poll(uint32_t now_ms) {
  while (serial_.available() > 0) {
    const int ch = serial_.read();
    if (ch >= 0) {
      feedByte(static_cast<uint8_t>(ch), now_ms);
    }
  }
}

void MaxM10sUbxRxOnlyDriver::feedByte(uint8_t b, uint32_t now_ms) {
  switch (state_) {
    case ParseState::kSync1:
      if (b == kUbxSync1) state_ = ParseState::kSync2;
      break;
    case ParseState::kSync2:
      if (b == kUbxSync2) {
        ck_a_ = 0;
        ck_b_ = 0;
        state_ = ParseState::kClass;
      } else if (b != kUbxSync1) {
        state_ = ParseState::kSync1;
      }
      break;
    case ParseState::kClass:
      msg_class_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      state_ = ParseState::kId;
      break;
    case ParseState::kId:
      msg_id_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      state_ = ParseState::kLen1;
      break;
    case ParseState::kLen1:
      msg_len_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      state_ = ParseState::kLen2;
      break;
    case ParseState::kLen2:
      msg_len_ = static_cast<uint16_t>(msg_len_ | (static_cast<uint16_t>(b) << 8));
      updateFletcher(b, &ck_a_, &ck_b_);
      pos_ = 0;
      if (msg_len_ > sizeof(payload_)) {
        state_ = ParseState::kSync1;
      } else {
        state_ = (msg_len_ == 0) ? ParseState::kCkA : ParseState::kPayload;
      }
      break;
    case ParseState::kPayload:
      payload_[pos_++] = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      if (pos_ >= msg_len_) state_ = ParseState::kCkA;
      break;
    case ParseState::kCkA:
      rx_ck_a_ = b;
      state_ = ParseState::kCkB;
      break;
    case ParseState::kCkB:
      if (rx_ck_a_ == ck_a_ && b == ck_b_ && msg_class_ == kClassNav && msg_id_ == kIdNavPvt) {
        handleNavPvt(payload_, msg_len_, now_ms);
      }
      state_ = ParseState::kSync1;
      break;
  }
}

void MaxM10sUbxRxOnlyDriver::handleNavPvt(const uint8_t *payload, uint16_t len, uint32_t now_ms) {
  if (len != kNavPvtLen) {
    return;
  }
  const uint16_t year = readLeU16(payload + 4);
  const uint8_t month = payload[6];
  const uint8_t day = payload[7];
  const uint8_t hour = payload[8];
  const uint8_t minute = payload[9];
  const uint8_t sec = payload[10];
  const uint8_t valid_bits = payload[11];
  const uint8_t fix_type = payload[20];
  const uint8_t flags = payload[21];
  const uint8_t num_sv = payload[23];
  const int32_t lon_e7 = readLeI32(payload + 24);
  const int32_t lat_e7 = readLeI32(payload + 28);
  const int32_t h_msl_mm = readLeI32(payload + 36);
  const int32_t vel_d_mms = readLeI32(payload + 56);
  const int32_t g_speed_mms = readLeI32(payload + 60);

  const bool fix_ok = (flags & 0x01U) != 0U;
  sample_.timestamp_ms = now_ms;
  sample_.lat_e7 = lat_e7;
  sample_.lon_e7 = lon_e7;
  sample_.alt_m = static_cast<float>(h_msl_mm) * 0.001f;
  sample_.vel_d_mps = static_cast<float>(vel_d_mms) * 0.001f;
  sample_.speed_mps = g_speed_mms > 0 ? (static_cast<float>(g_speed_mms) * 0.001f) : 0.0f;
  sample_.fix_type = fix_type;
  sample_.sat_count = num_sv;
  sample_.pos_valid = fix_ok && fix_type >= 2;
  sample_.alt_valid = fix_ok && fix_type >= 3;
  sample_.vel_valid = fix_ok && fix_type >= 2;
  sample_.sats_valid = true;

  if ((valid_bits & 0x03U) == 0x03U && year >= 2024 && year <= 2099 &&
      month >= 1 && month <= 12 && day >= 1 && day <= 31 &&
      hour <= 23 && minute <= 59 && sec <= 59) {
    utc_unix_s_ = civilToUnix(year, month, day, hour, minute, sec);
    utc_valid_ = (utc_unix_s_ > 0);
  }

  if (have_sample_) {
    const uint32_t dt_ms = core::elapsedMs(now_ms, last_pvt_ms_);
    if (dt_ms >= 60U && dt_ms <= 180U) {
      if (consecutive_10hz_intervals_ < 255U) {
        consecutive_10hz_intervals_++;
      }
    } else {
      consecutive_10hz_intervals_ = 0;
    }
  }
  have_sample_ = true;
  last_pvt_ms_ = now_ms;
  valid_pvt_count_++;
}

bool MaxM10sUbxRxOnlyDriver::latestSample(uint32_t now_ms, core::GnssSample *out) const {
  if (out == nullptr) {
    return false;
  }
  if (!have_sample_ || core::elapsedMs(now_ms, last_pvt_ms_) > kStaleTimeoutMs) {
    *out = core::GnssSample();
    return false;
  }
  *out = sample_;
  return true;
}

bool MaxM10sUbxRxOnlyDriver::latestUtc(uint32_t *out_unix_s) const {
  if (!utc_valid_ || out_unix_s == nullptr) {
    return false;
  }
  *out_unix_s = utc_unix_s_;
  return true;
}

bool MaxM10sUbxRxOnlyDriver::streamQualified(uint32_t now_ms) const {
  return have_sample_ && consecutive_10hz_intervals_ >= 4 &&
         core::elapsedMs(now_ms, last_pvt_ms_) <= kStaleTimeoutMs;
}

}  // namespace drivers
}  // namespace rocket
