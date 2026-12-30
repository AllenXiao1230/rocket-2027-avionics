#pragma once

#include <Wire.h>
#include <stdint.h>

namespace rocket {
namespace payload {

class Icm42688TriggerDriver {
 public:
  Icm42688TriggerDriver(TwoWire &wire, uint8_t address = 0x69);
  bool begin();
  bool readAccelMagG(float *out_g);
  bool readImuMag(float *out_accel_g, float *out_gyro_dps);

 private:
  bool writeReg(uint8_t reg, uint8_t val);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
};

}  // namespace payload
}  // namespace rocket
