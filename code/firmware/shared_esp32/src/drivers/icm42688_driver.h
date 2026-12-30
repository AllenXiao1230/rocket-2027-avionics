#pragma once

#include <Wire.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

class Icm42688Driver {
 public:
  Icm42688Driver(TwoWire &wire,
                 uint8_t address = 0x69,
                 uint8_t conflict_probe_addr = 0x00);

  bool begin();
  bool read(uint32_t now_us, core::ImuSample *out);
  bool isReady() const { return ready_; }
  bool i2cConflictDetected() const { return i2c_conflict_; }
  uint8_t address() const { return address_; }

 private:
  bool writeReg(uint8_t addr, uint8_t reg, uint8_t value);
  bool readRegs(uint8_t addr, uint8_t reg, uint8_t *buf, size_t len);
  uint8_t probeWhoAmI(uint8_t addr);

  TwoWire &wire_;
  uint8_t address_;
  uint8_t conflict_probe_addr_;
  bool ready_ = false;
  bool i2c_conflict_ = false;
  uint32_t sequence_ = 0;
};

}  // namespace drivers
}  // namespace rocket
