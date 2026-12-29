#pragma once

#include <stdint.h>

namespace rocket {
namespace payload {

// Isolated POF payload pin definitions (override via -D build flags once rocket_payload PCB freezes).
// Zero RF, zero Wi-Fi/BLE, zero wiring to avionics.

// ADS7253 dual simultaneous 12-bit SPI ADC (HSPI).
constexpr int kPinAdcSck = 12;
constexpr int kPinAdcMisoA = 13;
constexpr int kPinAdcMosi = 11;
constexpr int kPinAdcCs = 10;

// Bench fallback internal SAR ADC pins (PAYLOAD_USE_INTERNAL_ADC=1).
constexpr int kPinInternalAdcMeas = 1;
constexpr int kPinInternalAdcRef = 2;

// Autonomous ICM-42688-P accelerometer for >3 g liftoff trigger (I2C).
constexpr int kPinI2cSda = 4;
constexpr int kPinI2cScl = 5;
constexpr uint8_t kAddrIcm42688 = 0x68;

// Dedicated microSD SPI (FSPI).
constexpr int kPinSdSck = 8;
constexpr int kPinSdMiso = 18;
constexpr int kPinSdMosi = 19;
constexpr int kPinSdCs = 20;

}  // namespace payload
}  // namespace rocket
