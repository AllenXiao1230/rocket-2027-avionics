#pragma once

#include <Wire.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace drivers {

class Lis3mdlDriver {
 public:
  Lis3mdlDriver(TwoWire &wire, uint8_t address = 0x1C);

  bool begin();
  bool read(uint32_t now_us, core::MagSample *out);
  void setCalibration(const float hard_iron_uT[3],
                      const float soft_iron_diag[3],
                      bool valid);

  bool isReady() const { return ready_; }
  bool calibrationValid() const { return cal_valid_; }

 private:
  bool writeReg(uint8_t reg, uint8_t value);
  bool readRegs(uint8_t reg, uint8_t *buf, size_t len);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
  bool cal_valid_ = false;
  float hard_iron_uT_[3] = {0.0f, 0.0f, 0.0f};
  float soft_iron_diag_[3] = {1.0f, 1.0f, 1.0f};
  uint32_t sequence_ = 0;
};

}  // namespace drivers
}  // namespace rocket
