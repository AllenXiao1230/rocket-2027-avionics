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
constexpr uint8_t kRegGyroConfig0 = 0x4F;
constexpr uint8_t kRegAccelConfig0 = 0x50;
constexpr uint8_t kRegPwrMgmt0 = 0x4E;
constexpr uint8_t kRegAccelDataX1 = 0x1F;
constexpr float kLsbPerG = 2048.0f;       // +/-16 g
constexpr float kLsbPerDps = 16.4f;       // +/-2000 dps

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
      !writeReg(kRegGyroConfig0, 0x07) ||   // +/-2000 dps @ 200 Hz
      !writeReg(kRegAccelConfig0, 0x07) ||  // +/-16 g @ 200 Hz
      !writeReg(kRegPwrMgmt0, 0x0F)) {      // 6-axis Gyro + Accel LN mode
    return false;
  }
  delay(50);  // Gyro turn-on/settle per ICM-42688-P datasheet
  ready_ = true;
  return true;
}

bool Icm42688TriggerDriver::readImuMag(float *out_accel_g, float *out_gyro_dps) {
  if (!ready_ || out_accel_g == nullptr || out_gyro_dps == nullptr) {
    return false;
  }
  uint8_t raw[12] = {0};
  if (!readRegs(kRegAccelDataX1, raw, sizeof(raw))) {
    return false;
  }
  const float ax = static_cast<float>(readBeI16(raw + 0)) / kLsbPerG;
  const float ay = static_cast<float>(readBeI16(raw + 2)) / kLsbPerG;
  const float az = static_cast<float>(readBeI16(raw + 4)) / kLsbPerG;
  const float gx = static_cast<float>(readBeI16(raw + 6)) / kLsbPerDps;
  const float gy = static_cast<float>(readBeI16(raw + 8)) / kLsbPerDps;
  const float gz = static_cast<float>(readBeI16(raw + 10)) / kLsbPerDps;
  const float amag = sqrtf(ax * ax + ay * ay + az * az);
  const float gmag = sqrtf(gx * gx + gy * gy + gz * gz);
  if (!isfinite(amag) || !isfinite(gmag)) {
    return false;
  }
  *out_accel_g = amag;
  *out_gyro_dps = gmag;
  return true;
}

bool Icm42688TriggerDriver::readAccelMagG(float *out_g) {
  float gyro_unused = 0.0f;
  return readImuMag(out_g, &gyro_unused);
}

}  // namespace payload
}  // namespace rocket
