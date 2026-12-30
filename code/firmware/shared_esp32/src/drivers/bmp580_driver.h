#pragma once

#include <Wire.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

class Bmp580Driver {
 public:
  Bmp580Driver(TwoWire &wire, uint8_t address = 0x46);

  bool begin();
  bool read(uint32_t now_ms, core::BaroSample *out);
  bool isReady() const { return ready_; }
  bool isStuck() const { return stuck_; }

 private:
  bool writeReg(uint8_t reg, uint8_t value);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
  bool has_last_raw_ = false;
  bool stuck_ = false;
  uint32_t last_raw_p_u24_ = 0;
  uint16_t unchanged_count_ = 0;
};

}  // namespace drivers
}  // namespace rocket
