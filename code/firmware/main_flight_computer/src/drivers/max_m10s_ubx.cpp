#include "drivers/max_m10s_ubx.h"

#include <Arduino.h>
#include <string.h>

#include "drivers/ds3231_driver.h"

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kUbxSync1 = 0xB5;
constexpr uint8_t kUbxSync2 = 0x62;
constexpr uint8_t kClassNav = 0x01;
constexpr uint8_t kIdNavPvt = 0x07;
constexpr uint8_t kClassAck = 0x05;
constexpr uint8_t kIdAckAck = 0x01;
constexpr uint8_t kIdAckNak = 0x00;
constexpr uint8_t kClassCfg = 0x06;
constexpr uint8_t kIdCfgValset = 0x8A;
constexpr uint8_t kIdCfgValget = 0x8B;
constexpr uint16_t kNavPvtLen = 92;
constexpr uint32_t kGnssStaleTimeoutMs = 1500;

constexpr uint32_t kKeyRateMeas = 0x30210001U;              // U2, ms
constexpr uint32_t kKeyNavspgDynModel = 0x20110021U;        // E1, 8 = Airborne <4g
constexpr uint32_t kKeyMsgoutNavPvtUart1 = 0x20910007U;     // U1, 1 = per meas
constexpr uint32_t kKeyUart1OutprotNmea = 0x10740002U;      // L1, 0 = off
constexpr uint32_t kKeyUart1Baudrate = 0x40520001U;         // U4, 115200 bps (9600 factory fallback)

int32_t readLeI32(const uint8_t *p) {
  const uint32_t u = static_cast<uint32_t>(p[0]) |
                     (static_cast<uint32_t>(p[1]) << 8) |
                     (static_cast<uint32_t>(p[2]) << 16) |
                     (static_cast<uint32_t>(p[3]) << 24);
  return static_cast<int32_t>(u);
}

uint32_t readLeU32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint16_t readLeU16(const uint8_t *p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

void writeLeU32(uint8_t *p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

void updateFletcher(uint8_t b, uint8_t *ck_a, uint8_t *ck_b) {
  *ck_a = static_cast<uint8_t>(*ck_a + b);
  *ck_b = static_cast<uint8_t>(*ck_b + *ck_a);
}

}  // namespace

MaxM10sUbxDriver::MaxM10sUbxDriver(HardwareSerial &serial) : serial_(serial) {}

void MaxM10sUbxDriver::begin(int rx_pin, int tx_pin, uint32_t baud) {
  serial_.setRxBufferSize(1024);
  serial_.begin(baud, SERIAL_8N1, rx_pin, tx_pin);
  parse_state_ = ParseState::kSync1;
}

void MaxM10sUbxDriver::poll(uint32_t now_ms) {
  while (serial_.available() > 0) {
    const int ch = serial_.read();
    if (ch >= 0) {
      feedByte(static_cast<uint8_t>(ch), now_ms);
    }
  }
}

void MaxM10sUbxDriver::feedByte(uint8_t b, uint32_t now_ms) {
  switch (parse_state_) {
    case ParseState::kSync1:
      if (b == kUbxSync1) {
        parse_state_ = ParseState::kSync2;
      }
      break;
    case ParseState::kSync2:
      if (b == kUbxSync2) {
        ck_a_ = 0;
        ck_b_ = 0;
        parse_state_ = ParseState::kClass;
      } else if (b != kUbxSync1) {
        parse_state_ = ParseState::kSync1;
      }
      break;
    case ParseState::kClass:
      msg_class_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      parse_state_ = ParseState::kId;
      break;
    case ParseState::kId:
      msg_id_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      parse_state_ = ParseState::kLen1;
      break;
    case ParseState::kLen1:
      msg_len_ = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      parse_state_ = ParseState::kLen2;
      break;
    case ParseState::kLen2:
      msg_len_ = static_cast<uint16_t>(msg_len_ | (static_cast<uint16_t>(b) << 8));
      updateFletcher(b, &ck_a_, &ck_b_);
      payload_pos_ = 0;
      if (msg_len_ > sizeof(payload_)) {
        parse_state_ = ParseState::kSync1;
      } else if (msg_len_ == 0) {
        parse_state_ = ParseState::kCkA;
      } else {
        parse_state_ = ParseState::kPayload;
      }
      break;
    case ParseState::kPayload:
      payload_[payload_pos_++] = b;
      updateFletcher(b, &ck_a_, &ck_b_);
      if (payload_pos_ >= msg_len_) {
        parse_state_ = ParseState::kCkA;
      }
      break;
    case ParseState::kCkA:
      rx_ck_a_ = b;
      parse_state_ = ParseState::kCkB;
      break;
    case ParseState::kCkB:
      if (rx_ck_a_ == ck_a_ && b == ck_b_) {
        handleMessage(msg_class_, msg_id_, payload_, msg_len_, now_ms);
      }
      parse_state_ = ParseState::kSync1;
      break;
  }
}

void MaxM10sUbxDriver::handleMessage(uint8_t msg_class,
                                     uint8_t msg_id,
                                     const uint8_t *payload,
                                     uint16_t len,
                                     uint32_t now_ms) {
  if (msg_class == kClassNav && msg_id == kIdNavPvt && len == kNavPvtLen) {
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
    const bool has_2d = fix_ok && fix_type >= 2;
    const bool has_3d = fix_ok && fix_type >= 3;

    sample_.timestamp_ms = now_ms;
    sample_.lat_e7 = lat_e7;
    sample_.lon_e7 = lon_e7;
    sample_.alt_m = static_cast<float>(h_msl_mm) * 0.001f;
    sample_.vel_d_mps = static_cast<float>(vel_d_mms) * 0.001f;
    sample_.speed_mps = g_speed_mms > 0 ? (static_cast<float>(g_speed_mms) * 0.001f) : 0.0f;
    sample_.fix_type = fix_type;
    sample_.sat_count = num_sv;
    sample_.pos_valid = has_2d;
    sample_.alt_valid = has_3d;
    sample_.vel_valid = has_2d;
    sample_.sats_valid = true;

    if ((valid_bits & 0x03U) == 0x03U && year >= 2024 && year <= 2099 &&
        month >= 1 && month <= 12 && day >= 1 && day <= 31 &&
        hour <= 23 && minute <= 59 && sec <= 59) {
      utc_unix_s_ = Ds3231Driver::civilToUnix(year, month, day, hour, minute, sec);
      utc_valid_ = (utc_unix_s_ > 0);
    }

    have_sample_ = true;
    last_pvt_ms_ = now_ms;
    pvt_count_++;
    return;
  }

  if (msg_class == kClassAck && len == 2) {
    if (ack_pending_ && payload[0] == kClassCfg && payload[1] == kIdCfgValset) {
      ack_received_ = true;
      ack_ok_ = (msg_id == kIdAckAck);
      ack_pending_ = false;
    }
    return;
  }

  if (msg_class == kClassCfg && msg_id == kIdCfgValget && len >= 10) {
    // Expect version=1, layer=0 (RAM), followed by key(4)+value pairs.
    bool saw_rate = false;
    bool saw_dyn = false;
    size_t pos = 4;
    while (pos + 4 <= len) {
      const uint32_t key = readLeU32(payload + pos);
      pos += 4;
      if (key == kKeyRateMeas && pos + 2 <= len) {
        const uint16_t meas_ms = readLeU16(payload + pos);
        pos += 2;
        saw_rate = (meas_ms == 100);
      } else if (key == kKeyNavspgDynModel && pos + 1 <= len) {
        const uint8_t dyn = payload[pos++];
        saw_dyn = (dyn == 8);
      } else if (key == kKeyMsgoutNavPvtUart1 && pos + 1 <= len) {
        pos += 1;
      } else if (key == kKeyUart1OutprotNmea && pos + 1 <= len) {
        pos += 1;
      } else if (key == kKeyUart1Baudrate && pos + 4 <= len) {
        observed_baud_ = readLeU32(payload + pos);
        pos += 4;
      } else {
        break;
      }
    }
    if (saw_rate && saw_dyn) {
      valget_ok_ = true;
    }
  }
}

void MaxM10sUbxDriver::sendUbx(uint8_t msg_class,
                               uint8_t msg_id,
                               const uint8_t *payload,
                               uint16_t len) {
  uint8_t ck_a = 0;
  uint8_t ck_b = 0;
  const uint8_t hdr[6] = {
      kUbxSync1,
      kUbxSync2,
      msg_class,
      msg_id,
      static_cast<uint8_t>(len & 0xFFU),
      static_cast<uint8_t>((len >> 8) & 0xFFU),
  };
  for (size_t i = 2; i < 6; ++i) {
    updateFletcher(hdr[i], &ck_a, &ck_b);
  }
  for (uint16_t i = 0; i < len; ++i) {
    updateFletcher(payload[i], &ck_a, &ck_b);
  }
  serial_.write(hdr, sizeof(hdr));
  if (len > 0 && payload != nullptr) {
    serial_.write(payload, len);
  }
  serial_.write(ck_a);
  serial_.write(ck_b);
}

bool MaxM10sUbxDriver::latestSample(uint32_t now_ms, core::GnssSample *out) const {
  if (out == nullptr) {
    return false;
  }
  if (!have_sample_ || core::elapsedMs(now_ms, last_pvt_ms_) > kGnssStaleTimeoutMs) {
    *out = core::GnssSample();
    return false;
  }
  *out = sample_;
  return true;
}

bool MaxM10sUbxDriver::latestUtc(uint32_t *out_unix_s) const {
  if (!utc_valid_ || out_unix_s == nullptr) {
    return false;
  }
  *out_unix_s = utc_unix_s_;
  return true;
}

bool MaxM10sUbxDriver::configureSafeMode(core::FlightState state,
                                         bool physical_safe_low,
                                         bool gnss_locked,
                                         uint8_t expected_cfg_id) {
  // Wired-Only SAFE GNSS Service gate (ADR-0041): refuse all TX outside SAFE.
  if (state != core::FlightState::kSafe || !physical_safe_low || gnss_locked) {
    return false;
  }

  // UBX-CFG-VALSET (version=0, layers=RAM|BBR=0x03, reserved=0,0).
  uint8_t valset[4 + (4 + 2) + (4 + 1) + (4 + 1) + (4 + 1)];
  size_t p = 0;
  valset[p++] = 0x00;  // version
  valset[p++] = 0x03;  // layers: RAM + BBR
  valset[p++] = 0x00;
  valset[p++] = 0x00;

  writeLeU32(valset + p, kKeyRateMeas);
  p += 4;
  valset[p++] = 100;  // 100 ms => 10 Hz
  valset[p++] = 0;

  writeLeU32(valset + p, kKeyNavspgDynModel);
  p += 4;
  valset[p++] = 8;    // Airborne <4g
  writeLeU32(valset + p, kKeyMsgoutNavPvtUart1);
  p += 4;
  valset[p++] = 1;    // 1 PVT per measurement
  writeLeU32(valset + p, kKeyUart1OutprotNmea);
  p += 4;
  valset[p++] = 0;    // Disable NMEA on UART1

  ack_pending_ = true;
  ack_received_ = false;
  ack_ok_ = false;
  valget_ok_ = false;
  sendUbx(kClassCfg, kIdCfgValset, valset, static_cast<uint16_t>(p));

  const uint32_t start = millis();
  while (core::elapsedMs(millis(), start) < 300U && !ack_received_) {
    poll(millis());
    delay(2);
  }
  if (!ack_received_ || !ack_ok_) {
    ack_pending_ = false;
    qualified_ = false;
    return false;
  }

  // Read back with UBX-CFG-VALGET (RAM layer) to confirm settings took effect.
  uint8_t valget[4 + 8];
  valget[0] = 0x00;  // poll request
  valget[1] = 0x00;  // RAM layer
  valget[2] = 0x00;
  valget[3] = 0x00;
  writeLeU32(valget + 4, kKeyRateMeas);
  writeLeU32(valget + 8, kKeyNavspgDynModel);
  sendUbx(kClassCfg, kIdCfgValget, valget, sizeof(valget));

  const uint32_t vg_start = millis();
  while (core::elapsedMs(millis(), vg_start) < 300U && !valget_ok_) {
    poll(millis());
    delay(2);
  }

  qualified_ = valget_ok_;
  observed_cfg_id_ = valget_ok_ ? expected_cfg_id : 0;
  return qualified_;
}

bool MaxM10sUbxDriver::verifyConfigReadOnly(core::FlightState state,
                                            bool physical_safe_low,
                                            uint8_t expected_cfg_id) {
  // Wired-Only SAFE GNSS Service gate (ADR-0041): refuse even poll TX outside SAFE.
  if (state != core::FlightState::kSafe || !physical_safe_low) {
    return false;
  }

  valget_ok_ = false;
  uint8_t valget[4 + 12];
  valget[0] = 0x00;  // poll request
  valget[1] = 0x00;  // RAM layer
  valget[2] = 0x00;
  valget[3] = 0x00;
  writeLeU32(valget + 4, kKeyRateMeas);
  writeLeU32(valget + 8, kKeyNavspgDynModel);
  writeLeU32(valget + 12, kKeyUart1Baudrate);
  sendUbx(kClassCfg, kIdCfgValget, valget, sizeof(valget));

  const uint32_t vg_start = millis();
  while (core::elapsedMs(millis(), vg_start) < 300U && !valget_ok_) {
    poll(millis());
    delay(2);
  }

  qualified_ = valget_ok_;
  observed_cfg_id_ = valget_ok_ ? expected_cfg_id : 0;
  return qualified_;
}

}  // namespace drivers
}  // namespace rocket
