#include "drivers/servo_recovery.h"

#include <Arduino.h>

#include "model/flight_types.h"

namespace rocket {
namespace drivers {

#if !defined(BUILD_SAFETY_OBSERVE_ONLY) && \
    (defined(BUILD_SAFETY_GROUND_TEST) || defined(BUILD_SAFETY_FLIGHT_LIVE))
namespace {
// 50 Hz servo signal (20,000 us period) with 16-bit LEDC resolution.
constexpr uint32_t kServoFreqHz = 50;
constexpr uint8_t kServoResolutionBits = 16;
constexpr uint32_t kServoDeployPulseUs = 2000;
constexpr uint32_t kServoDeployDuty =
    (kServoDeployPulseUs * ((1U << kServoResolutionBits) - 1U)) / 20000U;
}  // namespace
#endif

ServoRecoveryDriver::ServoRecoveryDriver(int mosfet_pin, int pwm_pin, uint8_t ledc_channel)
    : mosfet_pin_(mosfet_pin), pwm_pin_(pwm_pin), ledc_channel_(ledc_channel) {}

void ServoRecoveryDriver::init() {
  pinMode(mosfet_pin_, OUTPUT);
  digitalWrite(mosfet_pin_, LOW);
  pinMode(pwm_pin_, OUTPUT);
  digitalWrite(pwm_pin_, LOW);

#if !defined(BUILD_SAFETY_OBSERVE_ONLY) && \
    (defined(BUILD_SAFETY_GROUND_TEST) || defined(BUILD_SAFETY_FLIGHT_LIVE))
  ledcSetup(ledc_channel_, kServoFreqHz, kServoResolutionBits);
  ledcAttachPin(pwm_pin_, ledc_channel_);
  ledcWrite(ledc_channel_, 0);
#endif
  energized_ = false;
}

void ServoRecoveryDriver::forceSafeOff() {
  digitalWrite(mosfet_pin_, LOW);
#if !defined(BUILD_SAFETY_OBSERVE_ONLY) && \
    (defined(BUILD_SAFETY_GROUND_TEST) || defined(BUILD_SAFETY_FLIGHT_LIVE))
  ledcWrite(ledc_channel_, 0);
#else
  digitalWrite(pwm_pin_, LOW);
#endif
  energized_ = false;
}

void ServoRecoveryDriver::apply(const core::RecoveryOutput &out) {
#if !defined(BUILD_SAFETY_OBSERVE_ONLY) && \
    (defined(BUILD_SAFETY_GROUND_TEST) || defined(BUILD_SAFETY_FLIGHT_LIVE))
  if (out.mosfet_enable && out.pwm_active && !out.stall_cutoff_triggered) {
    digitalWrite(mosfet_pin_, HIGH);
    ledcWrite(ledc_channel_, kServoDeployDuty);
    energized_ = true;
  } else {
    forceSafeOff();
  }
#else
  // ObserveOnly build: ALWAYS drive both pins LOW; no runtime bypass exists.
  (void)out;
  forceSafeOff();
#endif
}

}  // namespace drivers
}  // namespace rocket
