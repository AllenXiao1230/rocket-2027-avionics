#pragma once

#include <stdint.h>

#include "model/flight_types.h"

namespace rocket {
namespace drivers {

class AuxPeripherals {
 public:
  void begin();
  uint16_t readBatteryMv();
  bool readWaterDetected();
  bool readMagSwitchActive();
  void updateBuzzer(uint32_t now_ms, core::FlightState state, bool fault_active);

 private:
  uint32_t last_buzz_toggle_ms_ = 0;
  bool buzz_on_ = false;
};

}  // namespace drivers
}  // namespace rocket
