#include "drivers/aux_peripherals.h"

#include <Arduino.h>

#include "board/main_rev2_pins.h"

namespace rocket {
namespace drivers {

namespace {
constexpr uint32_t kBuzzerFreqHz = 2700;
constexpr uint8_t kBuzzerResBits = 10;
constexpr uint32_t kBuzzerDutyOn = 512;  // 50% square wave
}  // namespace

void AuxPeripherals::begin() {
  pinMode(board::kPinBatteryAdc, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(board::kPinBatteryAdc, ADC_11db);

  pinMode(board::kPinWaterPower, OUTPUT);
  digitalWrite(board::kPinWaterPower, LOW);
  pinMode(board::kPinWaterSense, INPUT);

  pinMode(board::kPinMagSwitch, INPUT_PULLUP);

  ledcSetup(board::kLedcChBuzzer, kBuzzerFreqHz, kBuzzerResBits);
  ledcAttachPin(board::kPinBuzzer, board::kLedcChBuzzer);
  ledcWrite(board::kLedcChBuzzer, 0);
}

uint16_t AuxPeripherals::readBatteryMv() {
  uint32_t sum_mv = 0;
  for (int i = 0; i < 4; ++i) {
    sum_mv += analogReadMilliVolts(board::kPinBatteryAdc);
  }
  const float avg_mv = static_cast<float>(sum_mv) * 0.25f;
  const float pack_mv = avg_mv * board::kBatteryDividerScale;
  if (pack_mv <= 0.0f) {
    return 0;
  }
  if (pack_mv >= 65535.0f) {
    return 65535;
  }
  return static_cast<uint16_t>(pack_mv + 0.5f);
}

bool AuxPeripherals::readWaterDetected() {
  // Pulse power briefly to prevent probe electrolysis in salt water.
  digitalWrite(board::kPinWaterPower, HIGH);
  delayMicroseconds(150);
  const bool wet = (digitalRead(board::kPinWaterSense) == HIGH);
  digitalWrite(board::kPinWaterPower, LOW);
  return wet;
}

bool AuxPeripherals::readMagSwitchActive() {
  return digitalRead(board::kPinMagSwitch) == LOW;
}

void AuxPeripherals::updateBuzzer(uint32_t now_ms,
                                  core::FlightState state,
                                  bool fault_active) {
  uint32_t on_ms = 0;
  uint32_t off_ms = 0;
  if (fault_active || state == core::FlightState::kAbort) {
    on_ms = 120;
    off_ms = 120;
  } else if (state == core::FlightState::kArmed) {
    on_ms = 100;
    off_ms = 400;
  } else if (state == core::FlightState::kLanded) {
    on_ms = 250;
    off_ms = 750;
  } else {
    if (buzz_on_) {
      ledcWrite(board::kLedcChBuzzer, 0);
      buzz_on_ = false;
    }
    return;
  }

  const uint32_t wait_ms = buzz_on_ ? on_ms : off_ms;
  if (core::elapsedMs(now_ms, last_buzz_toggle_ms_) >= wait_ms) {
    last_buzz_toggle_ms_ = now_ms;
    buzz_on_ = !buzz_on_;
    ledcWrite(board::kLedcChBuzzer, buzz_on_ ? kBuzzerDutyOn : 0);
  }
}

}  // namespace drivers
}  // namespace rocket
