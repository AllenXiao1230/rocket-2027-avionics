#include "drivers/bmp580_driver.h"

#include <Arduino.h>
#include <math.h>

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kRegChipId = 0x01;
constexpr uint8_t kChipIdBmp580 = 0x50;
constexpr uint8_t kRegTempDataXlsb = 0x1D;
constexpr uint8_t kRegDspConfig = 0x30;
constexpr uint8_t kRegDspIir = 0x31;
constexpr uint8_t kRegOsrConfig = 0x36;
constexpr uint8_t kRegOdrConfig = 0x37;
constexpr uint8_t kRegCmd = 0x7E;
constexpr uint8_t kCmdSoftReset = 0xB6;

constexpr float kMinPressurePa = 10000.0f;
constexpr float kMaxPressurePa = 120000.0f;
// 25 identical raw 24-bit pressure samples at 50 Hz (~500 ms) flags a frozen BMP580.
constexpr uint16_t kStuckSampleThreshold = 25;

int32_t signExtend24(uint32_t raw) {
  if ((raw & 0x00800000U) != 0U) {
    return static_cast<int32_t>(raw | 0xFF000000U);
  }
  return static_cast<int32_t>(raw);
}

}  // namespace

Bmp580Driver::Bmp580Driver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Bmp580Driver::writeReg(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Bmp580Driver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  if (wire_.endTransmission(false) != 0) {
    return false;
  }
  const size_t got = wire_.requestFrom(static_cast<int>(address_), static_cast<int>(len));
  if (got != len) {
    while (wire_.available() > 0) {
      (void)wire_.read();
    }
    return false;
  }
  for (size_t i = 0; i < len; ++i) {
    buf[i] = static_cast<uint8_t>(wire_.read());
  }
  return true;
}

bool Bmp580Driver::begin() {
  ready_ = false;
  stuck_ = false;
  has_last_raw_ = false;
  last_raw_p_u24_ = 0;
  unchanged_count_ = 0;

  uint8_t chip_id = 0;
  if (!readRegs(kRegChipId, &chip_id, 1) || chip_id != kChipIdBmp580) {
    return false;
  }

  if (!writeReg(kRegCmd, kCmdSoftReset)) {
    return false;
  }
  delay(5);

  if (!readRegs(kRegChipId, &chip_id, 1) || chip_id != kChipIdBmp580) {
    return false;
  }

  // BMP580: 50 Hz normal mode, press_en=1, 8x pressure OSR, 2x temp OSR, IIR coeff 3.
  if (!writeReg(kRegDspConfig, 0x28) ||
      !writeReg(kRegDspIir, 0x12) ||
      !writeReg(kRegOsrConfig, 0x59) ||
      !writeReg(kRegOdrConfig, 0xBD)) {
    return false;
  }

  ready_ = true;
  return true;
}

bool Bmp580Driver::read(uint32_t now_ms, core::BaroSample *out) {
  if (out == nullptr) {
    return false;
  }
  out->valid = false;
  out->timestamp_ms = now_ms;
  if (!ready_) {
    return false;
  }

  uint8_t raw[6] = {0};
  if (!readRegs(kRegTempDataXlsb, raw, sizeof(raw))) {
    return false;
  }

  const uint32_t t_u24 = static_cast<uint32_t>(raw[0]) |
                         (static_cast<uint32_t>(raw[1]) << 8) |
                         (static_cast<uint32_t>(raw[2]) << 16);
  const uint32_t p_u24 = static_cast<uint32_t>(raw[3]) |
                         (static_cast<uint32_t>(raw[4]) << 8) |
                         (static_cast<uint32_t>(raw[5]) << 16);

  if (has_last_raw_ && p_u24 == last_raw_p_u24_) {
    if (unchanged_count_ < 0xFFFFU) {
      unchanged_count_++;
    }
    if (unchanged_count_ >= kStuckSampleThreshold) {
      stuck_ = true;
      return false;
    }
  } else {
    has_last_raw_ = true;
    last_raw_p_u24_ = p_u24;
    unchanged_count_ = 0;
    stuck_ = false;
  }

  const float temp_c = static_cast<float>(signExtend24(t_u24)) / 65536.0f;
  const float press_pa = static_cast<float>(p_u24) / 64.0f;

  if (!isfinite(temp_c) || !isfinite(press_pa) ||
      press_pa < kMinPressurePa || press_pa > kMaxPressurePa) {
    return false;
  }

  out->pressure_pa = press_pa;
  out->temperature_c = temp_c;
  out->altitude_m = 44330.0f * (1.0f - powf(press_pa / 101325.0f, 0.19029495f));
  out->valid = isfinite(out->altitude_m);
  return out->valid;
}

}  // namespace drivers
}  // namespace rocket
