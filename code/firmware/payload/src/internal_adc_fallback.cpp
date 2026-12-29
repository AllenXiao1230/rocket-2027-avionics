#include "internal_adc_fallback.h"

#include <Arduino.h>

namespace rocket {
namespace payload {

InternalAdcFallback::InternalAdcFallback(int pin_meas, int pin_ref)
    : pin_meas_(pin_meas), pin_ref_(pin_ref) {}

bool InternalAdcFallback::begin() {
  analogReadResolution(12);
  pinMode(pin_meas_, INPUT);
  pinMode(pin_ref_, INPUT);
  return true;
}

bool InternalAdcFallback::readPair(PofSamplePair *out) {
  if (out == nullptr) {
    return false;
  }
  out->ch_meas = static_cast<uint16_t>(analogRead(pin_meas_) & 0x0FFFU);
  out->ch_ref = static_cast<uint16_t>(analogRead(pin_ref_) & 0x0FFFU);
  return true;
}

}  // namespace payload
}  // namespace rocket
