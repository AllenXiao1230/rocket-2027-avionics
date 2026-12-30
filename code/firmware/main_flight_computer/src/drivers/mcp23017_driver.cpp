#include "drivers/mcp23017_driver.h"

#include <Arduino.h>

#include "board/main_rev2_pins.h"

namespace rocket {
namespace drivers {

namespace {

constexpr uint8_t kRegIoDirA = 0x00;
constexpr uint8_t kRegIoDirB = 0x01;
constexpr uint8_t kRegGppuA = 0x0C;
constexpr uint8_t kRegOlatA = 0x14;

constexpr uint8_t kCamMask = static_cast<uint8_t>((1U << board::kMcpGpaCam1) |
                                                  (1U << board::kMcpGpaCam2));
constexpr uint8_t kGpsRstMask = static_cast<uint8_t>(1U << board::kMcpGpaGpsRst);
constexpr uint32_t kCamPulseLowGuardMs = 60;  // Minimum LOW separation between pulses

}  // namespace

Mcp23017Driver::Mcp23017Driver(TwoWire &wire, uint8_t address)
    : wire_(wire), address_(address) {}

bool Mcp23017Driver::writeReg(uint8_t reg, uint8_t value) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  wire_.write(value);
  return wire_.endTransmission() == 0;
}

bool Mcp23017Driver::readReg(uint8_t reg, uint8_t *out) {
  wire_.beginTransmission(address_);
  wire_.write(reg);
  if (wire_.endTransmission(false) != 0) {
    return false;
  }
  if (wire_.requestFrom(static_cast<int>(address_), 1) != 1) {
    return false;
  }
  *out = static_cast<uint8_t>(wire_.read());
  return true;
}

bool Mcp23017Driver::begin() {
  ready_ = false;
  uint8_t probe = 0;
  if (!readReg(kRegIoDirA, &probe)) {
    return false;
  }

  // GPA0=CAM_2 (OUT), GPA1=CAM_1 (OUT), GPA2=ICM_INT1 (IN),
  // GPA3=GPS_INT (IN), GPA4=GPS_RST (OUT), GPA5..7 (IN) => IODIRA = 0xEC.
  olata_ = kGpsRstMask;  // Keep GPS_RST released (HIGH), cameras LOW.
  if (!writeReg(kRegOlatA, olata_) ||
      !writeReg(kRegIoDirA, 0xEC) ||
      !writeReg(kRegIoDirB, 0xFF) ||
      !writeReg(kRegGppuA, 0x0C)) {
    return false;
  }

  pulse_active_ = false;
  guard_active_ = false;
  ready_ = true;
  return true;
}

void Mcp23017Driver::triggerCameraPulse(uint32_t now_ms, uint16_t duration_ms) {
  if (!ready_ || duration_ms == 0 || pulse_active_ || guard_active_) {
    return;
  }
  olata_ = static_cast<uint8_t>(olata_ | kCamMask);
  if (writeReg(kRegOlatA, olata_)) {
    pulse_active_ = true;
    pulse_start_ms_ = now_ms;
    pulse_duration_ms_ = duration_ms;
  }
}

void Mcp23017Driver::poll(uint32_t now_ms) {
  if (!ready_) {
    return;
  }
  if (pulse_active_) {
    if (core::elapsedMs(now_ms, pulse_start_ms_) >= pulse_duration_ms_) {
      olata_ = static_cast<uint8_t>(olata_ & ~kCamMask);
      (void)writeReg(kRegOlatA, olata_);
      pulse_active_ = false;
      guard_active_ = true;
      guard_start_ms_ = now_ms;
    }
    return;
  }
  if (guard_active_ && core::elapsedMs(now_ms, guard_start_ms_) >= kCamPulseLowGuardMs) {
    guard_active_ = false;
  }
}

bool Mcp23017Driver::pulseGpsReset(core::FlightState state, bool physical_safe_low) {
  // Strictly gated to SAFE with physical safety key inserted (ADR-0041).
  if (!ready_ || state != core::FlightState::kSafe || !physical_safe_low) {
    return false;
  }
  olata_ = static_cast<uint8_t>(olata_ & ~kGpsRstMask);
  if (!writeReg(kRegOlatA, olata_)) {
    return false;
  }
  delay(20);
  olata_ = static_cast<uint8_t>(olata_ | kGpsRstMask);
  return writeReg(kRegOlatA, olata_);
}

}  // namespace drivers
}  // namespace rocket
