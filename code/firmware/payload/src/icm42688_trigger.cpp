#include "icm42688_trigger.h"

#include <Arduino.h>
#include <math.h>

namespace rocket {
namespace payload {

namespace {
constexpr uint8_t kRegBankSel = 0x76;
constexpr uint8_t kRegWhoAmI = 0x75;
constexpr uint8_t kWhoAmIExpected = 0x47;
constexpr uint8_t kRegDeviceConfig = 0x11;
constexpr uint8_t kRegAccelConfig0 = 0x50;
constexpr uint8_t kRegPwrMgmt0 = 0x4E;
constexpr uint8_t kRegAccelDataX1 = 0x1F;
constexpr float kLsbPerG = 2048.0f;

int16_t readBeI16(const uint8_t *p) {
  return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) |
                              static_cast<uint16_t>(p[1]));
}
}  // namespace

Icm42688TriggerDriver::Icm42688TriggerDriver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Icm42688TriggerDriver::writeReg(uint8_t reg, uint8_t val) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(val);
  return wire_.endTransmission() == 0;
}

bool Icm42688TriggerDriver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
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

bool Icm42688TriggerDriver::begin() {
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
      !writeReg(kRegAccelConfig0, 0x07) ||
      !writeReg(kRegPwrMgmt0, 0x03)) {  // Accel LN only (saves power on isolated payload)
    return false;
  }
  delay(5);
  ready_ = true;
  return true;
}

bool Icm42688TriggerDriver::readAccelMagG(float *out_g) {
  if (!ready_ || out_g == nullptr) {
    return false;
  }
  uint8_t raw[6] = {0};
  if (!readRegs(kRegAccelDataX1, raw, sizeof(raw))) {
    return false;
  }
  const float ax = static_cast<float>(readBeI16(raw + 0)) / kLsbPerG;
  const float ay = static_cast<float>(readBeI16(raw + 2)) / kLsbPerG;
  const float az = static_cast<float>(readBeI16(raw + 4)) / kLsbPerG;
  const float mag = sqrtf(ax * ax + ay * ay + az * az);
  if (!isfinite(mag)) {
    return false;
  }
  *out_g = mag;
  return true;
}

}  // namespace payload
}  // namespace rocket
