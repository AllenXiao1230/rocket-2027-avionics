#pragma once

#include "pof_adc.h"

namespace rocket {
namespace payload {

// Bench-only internal SAR ADC fallback (used before ADS7253 PCB population).
class InternalAdcFallback final : public IPofAdc {
 public:
  InternalAdcFallback(int pin_meas, int pin_ref);
  bool begin() override;
  bool readPair(PofSamplePair *out) override;

 private:
  int pin_meas_;
  int pin_ref_;
};

}  // namespace payload
}  // namespace rocket
