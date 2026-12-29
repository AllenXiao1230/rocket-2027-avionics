#include "drivers/bq25887_opt.h"

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kRegChgStatus1 = 0x0B;
constexpr uint8_t kRegAdcControl = 0x15;
constexpr uint8_t kRegVbatAdc1 = 0x1D;  // 2 bytes big-endian (1 mV/LSB, 0..19999 mV)

}  // namespace

Bq25887OptionalDriver::Bq25887OptionalDriver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Bq25887OptionalDriver::writeReg(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Bq25887OptionalDriver::readRegs(uint8_t reg, uint8_t *buf, size_t len) {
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

bool Bq25887OptionalDriver::begin() {
  present_ = false;
  wire_.beginTransmission(address_);
  if (wire_.endTransmission() != 0) {
    // Optional module not connected — stay silent and clear present flag.
    return false;
  }
  // Enable continuous 15-bit ADC conversion (ADC_EN=1, ADC_RATE=0, ADC_SAMPLE=00).
  if (!writeReg(kRegAdcControl, 0x80)) {
    return false;
  }
  present_ = true;
  return true;
}

bool Bq25887OptionalDriver::read(Bq25887Reading *out) {
  if (out == nullptr) {
    return false;
  }
  out->valid = false;
  if (!present_) {
    return false;
  }

  uint8_t chg = 0;
  uint8_t vbat_raw[2] = {0, 0};
  if (!readRegs(kRegChgStatus1, &chg, 1) ||
      !readRegs(kRegVbatAdc1, vbat_raw, sizeof(vbat_raw))) {
    return false;
  }

  const uint16_t vbat_mv = static_cast<uint16_t>(
      (static_cast<uint16_t>(vbat_raw[0]) << 8) |
      static_cast<uint16_t>(vbat_raw[1]));
  if (vbat_mv < 2000 || vbat_mv > 12000) {
    return false;
  }

  out->vbat_mv = vbat_mv;
  out->chg_status = static_cast<uint8_t>(chg & 0x07U);
  out->valid = true;
  return true;
}

}  // namespace drivers
}  // namespace rocket
