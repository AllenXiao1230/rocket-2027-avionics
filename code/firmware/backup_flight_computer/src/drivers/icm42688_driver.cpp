#include "drivers/icm42688_driver.h"

#include <Arduino.h>
#include <stdlib.h>

namespace rocket {
namespace drivers {

namespace {
constexpr uint8_t kRegBankSel = 0x76;
constexpr uint8_t kRegDeviceConfig = 0x11;
constexpr uint8_t kRegIntStatus = 0x2D;
constexpr uint8_t kRegTempData1 = 0x1D;
constexpr uint8_t kRegPwrMgmt0 = 0x4E;
constexpr uint8_t kRegGyroConfig0 = 0x4F;
constexpr uint8_t kRegAccelConfig0 = 0x50;
constexpr uint8_t kRegWhoAmI = 0x75;
constexpr uint8_t kWhoAmIExpected = 0x47;
constexpr uint8_t kIntDataRdyBit = 0x08;

constexpr float kG = 9.80665f;
constexpr float kAccelScale = kG / 2048.0f;
constexpr float kGyroScale = 0.017453292519943295f / 16.4f;
constexpr int16_t kSatThreshold = 32700;

int16_t readBeI16(const uint8_t *p) {
  return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) |
                              static_cast<uint16_t>(p[1]));
}
}  // namespace

Icm42688Driver::Icm42688Driver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Icm42688Driver::writeReg(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Icm42688Driver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  if (wire_.endTransmission(false) != 0) {
    return false;
  }
  if (wire_.requestFrom(static_cast<int>(address_), static_cast<int>(len)) != len) {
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

bool Icm42688Driver::begin() {
  ready_ = false;
  uint8_t who = 0;
  if (!writeReg(kRegBankSel, 0x00) ||
      !readRegs(kRegWhoAmI, &who, 1) ||
      who != kWhoAmIExpected) {
    return false;
  }
  if (!writeReg(kRegDeviceConfig, 0x01)) {
    return false;
  }
  delay(5);
  if (!writeReg(kRegBankSel, 0x00) ||
      !readRegs(kRegWhoAmI, &who, 1) ||
      who != kWhoAmIExpected) {
    return false;
  }
  if (!writeReg(kRegGyroConfig0, 0x07) ||
      !writeReg(kRegAccelConfig0, 0x07) ||
      !writeReg(kRegPwrMgmt0, 0x0F)) {
    return false;
  }
  delay(5);
  ready_ = true;
  return true;
}

bool Icm42688Driver::read(uint32_t now_us, core::ImuSample *out) {
  if (out == nullptr) {
    return false;
  }
  out->fresh = false;
  out->valid = false;
  out->timestamp_us = now_us;
  if (!ready_) {
    return false;
  }
  uint8_t status = 0;
  if (!readRegs(kRegIntStatus, &status, 1) || (status & kIntDataRdyBit) == 0U) {
    return false;
  }
  uint8_t raw[14] = {0};
  if (!readRegs(kRegTempData1, raw, sizeof(raw))) {
    return false;
  }
  const int16_t ax = readBeI16(raw + 2);
  const int16_t ay = readBeI16(raw + 4);
  const int16_t az = readBeI16(raw + 6);
  const int16_t gx = readBeI16(raw + 8);
  const int16_t gy = readBeI16(raw + 10);
  const int16_t gz = readBeI16(raw + 12);

  out->accel_mps2_b[0] = static_cast<float>(ax) * kAccelScale;
  out->accel_mps2_b[1] = static_cast<float>(ay) * kAccelScale;
  out->accel_mps2_b[2] = static_cast<float>(az) * kAccelScale;
  out->gyro_radps_b[0] = static_cast<float>(gx) * kGyroScale;
  out->gyro_radps_b[1] = static_cast<float>(gy) * kGyroScale;
  out->gyro_radps_b[2] = static_cast<float>(gz) * kGyroScale;
  out->accel_saturated = (abs(static_cast<int>(ax)) >= kSatThreshold) ||
                         (abs(static_cast<int>(ay)) >= kSatThreshold) ||
                         (abs(static_cast<int>(az)) >= kSatThreshold);
  out->gyro_saturated = (abs(static_cast<int>(gx)) >= kSatThreshold) ||
                        (abs(static_cast<int>(gy)) >= kSatThreshold) ||
                        (abs(static_cast<int>(gz)) >= kSatThreshold);
  out->sequence = ++sequence_;
  out->fresh = true;
  out->valid = true;
  return true;
}

}  // namespace drivers
}  // namespace rocket
