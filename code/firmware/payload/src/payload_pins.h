#pragma once

#include <stdint.h>

namespace rocket {
namespace payload {

// Isolated POF payload pin definitions aligned to POF 12-22 board (U301: ESP32-S3-WROOM-1-N8R8, 8 MB Flash).
// Override via -D build flags if a future PCB revision remaps pins.
// Zero RF during flight, zero wiring to avionics.

// Dual simultaneous SPI ADC (HSPI): ADS8353IPW (16-bit, 48-CLK) or ADS7253 (12-bit, 32-CLK).
constexpr int kPinAdcCs = 10;
constexpr int kPinAdcMosi = 11;
constexpr int kPinAdcSck = 12;
constexpr int kPinAdcMisoA = 13;

// Shared optical source enables (2026-12-30 single-LED decision: A HIGH, B LOW).
constexpr int kPinLedEnA = 15;
constexpr int kPinLedEnB = 16;

// Power / USB sense inputs.
constexpr int kPinBatSense = 1;
constexpr int kPinUsbVbusOk = 17;

// Bench fallback internal SAR ADC pins (PAYLOAD_USE_INTERNAL_ADC=1).
constexpr int kPinInternalAdcMeas = 2;
constexpr int kPinInternalAdcRef = 3;

// Autonomous ICM-42688-P (U303, 0x69) + DS3231SN (U304, 0x68) on shared I2C bus.
constexpr int kPinI2cSda = 8;
constexpr int kPinI2cScl = 9;
constexpr uint8_t kAddrIcm42688 = 0x69;
constexpr uint8_t kAddrDs3231 = 0x68;
constexpr int kPinImuInt1 = 18;

// Dedicated microSD SPI (FSPI) + card detect.
constexpr int kPinSdCs = 4;
constexpr int kPinSdMosi = 5;
constexpr int kPinSdSck = 6;
constexpr int kPinSdMiso = 7;
constexpr int kPinSdCd = 21;

}  // namespace payload
}  // namespace rocket
