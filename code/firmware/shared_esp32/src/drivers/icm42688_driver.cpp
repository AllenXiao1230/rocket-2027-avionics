#include "drivers/icm42688_driver.h"

#include <Arduino.h>
#include <math.h>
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

// Full-scale: +/-16 g (2048 LSB/g), +/-2000 dps (16.4 LSB/dps).
constexpr float kG = 9.80665f;
constexpr float kAccelScaleMps2PerLsb = kG / 2048.0f;
constexpr float kDegToRad = 0.017453292519943295f;
constexpr float kGyroScaleRadpsPerLsb = kDegToRad / 16.4f;
constexpr int16_t kSatThreshold = 32700;

int16_t readBeI16(const uint8_t *p) {
  return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) |
                              static_cast<uint16_t>(p[1]));
}

}  // namespace

Icm42688Driver::Icm42688Driver(TwoWire &wire,
                               uint8_t address,
                               uint8_t conflict_probe_addr)
    : wire_(wire),
      address_(address),
      conflict_probe_addr_(conflict_probe_addr) {}

bool Icm42688Driver::writeReg(uint8_t addr, uint8_t reg, uint8_t value) {
  wire_.beginTransmission(addr);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Icm42688Driver::readRegs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len) {
  wire_.beginTransmission(addr);
  wire_.write(reg);
  if (wire_.endTransmission(false) != 0) {
    return false;
  }
  const size_t got = wire_.requestFrom(static_cast<int>(addr), static_cast<int>(len));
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

uint8_t Icm42688Driver::probeWhoAmI(uint8_t addr) {
  uint8_t who = 0;
  if (!readRegs(addr, kRegWhoAmI, &who, 1)) {
    return 0;
  }
  return who;
}

bool Icm42688Driver::begin() {
  ready_ = false;
  i2c_conflict_ = false;

  if (!writeReg(address_, kRegBankSel, 0x00) ||
      probeWhoAmI(address_) != kWhoAmIExpected) {
    if (conflict_probe_addr_ != 0x00 && conflict_probe_addr_ != address_) {
      if (probeWhoAmI(conflict_probe_addr_) == kWhoAmIExpected) {
        // U5.1 AP_AD0 is still tied to GND (0x68), colliding with DS3231.
        i2c_conflict_ = true;
      }
    }
    return false;
  }

  if (!writeReg(address_, kRegDeviceConfig, 0x01)) {
    return false;
  }
  delay(5);

  if (!writeReg(address_, kRegBankSel, 0x00) ||
      probeWhoAmI(address_) != kWhoAmIExpected) {
    return false;
  }

  // GYRO_CONFIG0: +/-2000 dps (FS_SEL=0), ODR=200 Hz (0x07).
  // ACCEL_CONFIG0: +/-16 g (FS_SEL=0), ODR=200 Hz (0x07).
  // PWR_MGMT0: Gyro LN + Accel LN (0x0F).
  if (!writeReg(address_, kRegGyroConfig0, 0x07) ||
      !writeReg(address_, kRegAccelConfig0, 0x07) ||
      !writeReg(address_, kRegPwrMgmt0, 0x0F)) {
    return false;
  }
  // DS-000347: gyroscope requires >= 45 ms startup settling after entering LN mode.
  delay(50);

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
  if (!readRegs(address_, kRegIntStatus, &status, 1)) {
    return false;
  }
  if ((status & kIntDataRdyBit) == 0U) {
    return false;
  }

  uint8_t raw[14] = {0};
  if (!readRegs(address_, kRegTempData1, raw, sizeof(raw))) {
    return false;
  }

  const int16_t ax = readBeI16(raw + 2);
  const int16_t ay = readBeI16(raw + 4);
  const int16_t az = readBeI16(raw + 6);
  const int16_t gx = readBeI16(raw + 8);
  const int16_t gy = readBeI16(raw + 10);
  const int16_t gz = readBeI16(raw + 12);

  out->accel_mps2_b[0] = static_cast<float>(ax) * kAccelScaleMps2PerLsb;
  out->accel_mps2_b[1] = static_cast<float>(ay) * kAccelScaleMps2PerLsb;
  out->accel_mps2_b[2] = static_cast<float>(az) * kAccelScaleMps2PerLsb;
  out->gyro_radps_b[0] = static_cast<float>(gx) * kGyroScaleRadpsPerLsb;
  out->gyro_radps_b[1] = static_cast<float>(gy) * kGyroScaleRadpsPerLsb;
  out->gyro_radps_b[2] = static_cast<float>(gz) * kGyroScaleRadpsPerLsb;

  out->accel_saturated = (abs(static_cast<int>(ax)) >= kSatThreshold) ||
                         (abs(static_cast<int>(ay)) >= kSatThreshold) ||
                         (abs(static_cast<int>(az)) >= kSatThreshold);
  out->gyro_saturated = (abs(static_cast<int>(gx)) >= kSatThreshold) ||
                        (abs(static_cast<int>(gy)) >= kSatThreshold) ||
                        (abs(static_cast<int>(gz)) >= kSatThreshold);
  out->fifo_overrun = false;
  out->sequence = ++sequence_;
  out->fresh = true;
  out->valid = true;
  return true;
}

}  // namespace drivers
}  // namespace rocket
