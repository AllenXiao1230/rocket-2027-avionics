#pragma once

#include <Wire.h>
#include <stdint.h>

namespace rocket {
namespace drivers {

struct Bq25887Reading {
  bool valid = false;
  uint16_t vbat_mv = 0;
  uint8_t chg_status = 0;  // Raw bits 0..2 from CHG_STATUS1 (0x0B)
};

// Optional I2C probe for power_Rev2 BQ25887 (0x6A on I2C_EXT).
// Absence at boot clears isPresent() without raising any fault flag.
class Bq25887OptionalDriver {
 public:
  Bq25887OptionalDriver(TwoWire &wire, uint8_t address = 0x6A);

  bool begin();
  bool read(Bq25887Reading *out);
  bool isPresent() const { return present_; }

 private:
  bool writeReg(uint8_t reg, uint8_t value);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool present_ = false;
};

}  // namespace drivers
}  // namespace rocket
