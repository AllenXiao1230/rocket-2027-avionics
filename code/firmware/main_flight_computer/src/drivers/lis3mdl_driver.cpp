#include "drivers/lis3mdl_driver.h"

#include <Arduino.h>
#include <stdlib.h>

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kRegWhoAmI = 0x0F;
constexpr uint8_t kWhoAmIExpected = 0x3D;
constexpr uint8_t kRegCtrl1 = 0x20;
constexpr uint8_t kRegCtrl2 = 0x21;
constexpr uint8_t kRegCtrl3 = 0x22;
constexpr uint8_t kRegCtrl4 = 0x23;
constexpr uint8_t kRegCtrl5 = 0x24;
constexpr uint8_t kRegStatus = 0x27;
constexpr uint8_t kRegOutXL = 0x28;
constexpr uint8_t kAutoIncrement = 0x80;

constexpr uint8_t kStatusZyxda = 0x08;
constexpr uint8_t kStatusZyxor = 0x80;

// +/-4 gauss: 6842 LSB/gauss = 68.42 LSB/uT.
constexpr float kLsbPerUt = 68.42f;
constexpr int16_t kSatThreshold = 32700;

int16_t readLeI16(const uint8_t *p) {
  return static_cast<int16_t>(static_cast<uint16_t>(p[0]) |
                              (static_cast<uint16_t>(p[1]) << 8));
}

}  // namespace

Lis3mdlDriver::Lis3mdlDriver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Lis3mdlDriver::writeReg(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Lis3mdlDriver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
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

void Lis3mdlDriver::setCalibration(const float hard_iron_uT[3],
                                   const float soft_iron_diag[3],
                                   bool valid) {
  if (hard_iron_uT != nullptr) {
    for (int i = 0; i < 3; ++i) {
      hard_iron_uT_[i] = hard_iron_uT[i];
    }
  }
  if (soft_iron_diag != nullptr) {
    for (int i = 0; i < 3; ++i) {
      soft_iron_diag_[i] = soft_iron_diag[i];
    }
  }
  cal_valid_ = valid;
}

bool Lis3mdlDriver::begin() {
  ready_ = false;
  uint8_t who = 0;
  if (!readRegs(kRegWhoAmI, &who, 1) || who != kWhoAmIExpected) {
    return false;
  }

  // CTRL1: TEMP_EN=1, UHP XY (11), 80 Hz (111), FAST_ODR=0, ST=0 -> 0xFC.
  // CTRL2: +/-4 gauss (0x00).
  // CTRL3: continuous-conversion mode (0x00).
  // CTRL4: UHP Z-axis (0x0C).
  // CTRL5: BDU enabled (0x40).
  if (!writeReg(kRegCtrl1, 0xFC) ||
      !writeReg(kRegCtrl2, 0x00) ||
      !writeReg(kRegCtrl3, 0x00) ||
      !writeReg(kRegCtrl4, 0x0C) ||
      !writeReg(kRegCtrl5, 0x40)) {
    return false;
  }

  ready_ = true;
  return true;
}

bool Lis3mdlDriver::read(uint32_t now_us, core::MagSample *out) {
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
  if (!readRegs(kRegStatus, &status, 1)) {
    return false;
  }
  if ((status & kStatusZyxda) == 0U) {
    return false;
  }

  uint8_t raw[6] = {0};
  if (!readRegs(static_cast<uint8_t>(kRegOutXL | kAutoIncrement), raw, sizeof(raw))) {
    return false;
  }

  const int16_t mx = readLeI16(raw + 0);
  const int16_t my = readLeI16(raw + 2);
  const int16_t mz = readLeI16(raw + 4);

  const float rx = static_cast<float>(mx) / kLsbPerUt;
  const float ry = static_cast<float>(my) / kLsbPerUt;
  const float rz = static_cast<float>(mz) / kLsbPerUt;

  out->field_uT_b[0] = (rx - hard_iron_uT_[0]) * soft_iron_diag_[0];
  out->field_uT_b[1] = (ry - hard_iron_uT_[1]) * soft_iron_diag_[1];
  out->field_uT_b[2] = (rz - hard_iron_uT_[2]) * soft_iron_diag_[2];

  out->overrun = (status & kStatusZyxor) != 0U;
  out->saturated = (abs(static_cast<int>(mx)) >= kSatThreshold) ||
                   (abs(static_cast<int>(my)) >= kSatThreshold) ||
                   (abs(static_cast<int>(mz)) >= kSatThreshold);
  // Default uncalibrated: AttitudeEstimator gates mag fusion on calibration_valid.
  out->calibration_valid = cal_valid_;
  out->sequence = ++sequence_;
  out->fresh = true;
  out->valid = true;
  return true;
}

}  // namespace drivers
}  // namespace rocket
