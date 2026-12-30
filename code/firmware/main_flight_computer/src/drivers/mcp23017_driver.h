#pragma once

#include <Wire.h>
#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace drivers {

class Mcp23017Driver {
 public:
  Mcp23017Driver(TwoWire &wire, uint8_t address = 0x20);

  bool begin();
  void triggerCameraPulse(uint32_t now_ms, uint16_t duration_ms);
  void poll(uint32_t now_ms);
  bool pulseGpsReset(core::FlightState state, bool physical_safe_low);

  bool isReady() const { return ready_; }
  bool isPulseActive() const { return pulse_active_ || guard_active_; }

 private:
  bool writeReg(uint8_t reg, uint8_t value);
  bool readReg(uint8_t reg, uint8_t *out);

  TwoWire &wire_;
  uint8_t address_;
  bool ready_ = false;
  uint8_t olata_ = 0x10;  // GPS_RST (GPA4) HIGH, CAM_1/CAM_2 (GPA1/0) LOW
  bool pulse_active_ = false;
  bool guard_active_ = false;
  uint32_t pulse_start_ms_ = 0;
  uint16_t pulse_duration_ms_ = 0;
  uint32_t guard_start_ms_ = 0;
};

}  // namespace drivers
}  // namespace rocket
