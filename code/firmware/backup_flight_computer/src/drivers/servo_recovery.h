#pragma once

#include <stdint.h>

#include "recovery/recovery_manager.h"

namespace rocket {
namespace drivers {

// Compile-time 3-tier safety isolation for Backup CO2 #2 (Release_backup + PWM_B).
class ServoRecoveryDriver {
 public:
  ServoRecoveryDriver(int mosfet_pin, int pwm_pin, uint8_t ledc_channel);

  void init();
  void apply(const core::RecoveryOutput &out);
  void forceSafeOff();

 private:
  int mosfet_pin_;
  int pwm_pin_;
  uint8_t ledc_channel_;
  bool energized_ = false;
};

}  // namespace drivers
}  // namespace rocket
