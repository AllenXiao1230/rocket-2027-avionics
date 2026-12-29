#pragma once

#include <Wire.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

class Icm42688Driver {
 public:
  Icm42688Driver(TwoWire &wire, uint8_t address = 0x68);

  bool begin();
  bool read(uint32_t now_us, core::ImuSample *out);
  bool isReady() const { return ready_; }

 private:
  bool writeReg(uint8_t reg, uint8_t value);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
  uint32_t sequence_ = 0;
};

}  // namespace drivers
}  // namespace rocket
