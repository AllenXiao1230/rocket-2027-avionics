#pragma once

#include <stdint.h>

#include "recovery/recovery_manager.h"

namespace rocket {
namespace drivers {

// Compile-time 3-tier safety isolation for CO2 servo channels (Release + PWM).
// Under BUILD_SAFETY_OBSERVE_ONLY, zero energization/LEDC code is compiled in.
class ServoRecoveryDriver {
 public:
  ServoRecoveryDriver(int mosfet_pin, int pwm_pin, uint8_t ledc_channel);

  bool init();
  void apply(const core::RecoveryOutput &out);
  void forceSafeOff();
  bool isReady() const { return ready_; }

 private:
  int mosfet_pin_;
  int pwm_pin_;
  uint8_t ledc_channel_;
  bool ready_ = false;
  bool energized_ = false;
};

}  // namespace drivers
}  // namespace rocket
