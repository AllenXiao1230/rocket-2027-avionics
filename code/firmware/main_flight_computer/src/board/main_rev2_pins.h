#pragma once

#include <stddef.h>
#include <stdint.h>

#include "attestation/attestation_manager.h"

namespace rocket {
namespace board {

// Verified main_Rev2 pinout for Main Flight Computer (U1: ESP32-S3-WROOM-1-N16R2 / C2913205).
// Matches docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md §3.1 and §3.3.

// USB-UART0 (U25 CP2102N): binary protocol only; NO debug prints on Serial.
constexpr uint32_t kUsbSerialBaud = 115200;

// I2C_A (Wire): Primary sensor bus (400 kHz, fallback 100 kHz).
constexpr int kPinI2cAScl = 11;
constexpr int kPinI2cASda = 12;
constexpr uint32_t kI2cAClockPrimaryHz = 400000;
constexpr uint32_t kI2cAClockFallbackHz = 100000;
constexpr uint16_t kI2cTimeoutMs = 20;

// U5 (ICM-42688-P) reworked AP_AD0 -> SEN_3V3 => 0x69 (avoids DS3231 fixed 0x68).
constexpr uint8_t kAddrIcm42688 = 0x69;
constexpr uint8_t kAddrIcm42688Conflict = 0x68;
constexpr uint8_t kAddrBmp580 = 0x46;
constexpr uint8_t kAddrDs3231 = 0x68;
constexpr uint8_t kAddrLis3mdl = 0x1C;

// I2C_EXT (Wire1): Expansion bus. Rev2 has no cross-board BQ25887 I2C link (power:J_BQI2C is bench-debug only);
// battery voltage comes from ADC_IN (CN4). BQ25887 probe stays optional and silent when absent.
constexpr int kPinI2cExtScl = 14;
constexpr int kPinI2cExtSda = 13;
constexpr uint32_t kI2cExtClockHz = 100000;
constexpr uint8_t kAddrMcp23017 = 0x20;
constexpr uint8_t kAddrBq25887 = 0x6A;  // Optional; probe at boot without fault (NOTE: TI SLUSD89B p.27=0x6A vs p.29/31=0x6B; verify via bench I2C scan).

// MCP23017 Port A bit assignments.
constexpr uint8_t kMcpGpaCam2 = 0;      // OUTPUT: Backup camera sync pulse
constexpr uint8_t kMcpGpaCam1 = 1;      // OUTPUT: Main camera sync pulse
constexpr uint8_t kMcpGpaIcmInt1 = 2;   // INPUT:  ICM-42688-P INT1
constexpr uint8_t kMcpGpaGpsInt = 3;    // INPUT:  MAX-M10S EXTINT
constexpr uint8_t kMcpGpaGpsRst = 4;    // OUTPUT: MAX-M10S RESET_N (active LOW, SAFE only)

// LoRa SPI (HSPI, U2 E22-900M22S).
constexpr int kPinLoraNss = 35;
constexpr int kPinLoraSck = 36;
constexpr int kPinLoraMosi = 37;
constexpr int kPinLoraMiso = 38;
constexpr int kPinLoraNrst = 39;
constexpr int kPinLoraBusy = 40;
constexpr int kPinLoraDio1 = 41;
constexpr int kPinLoraTxEn = 42;
constexpr int kPinLoraRxEn = 45;

// LoRa PHY settings (921.5 MHz / 500 kHz / SF8 / CR 4/5 / 22 dBm / TCXO 1.8 V).
constexpr float kLoraFreqMhz = 921.5f;
constexpr float kLoraBwKhz = 500.0f;
constexpr uint8_t kLoraSf = 8;
constexpr uint8_t kLoraCrDenom = 5;
constexpr uint8_t kLoraSyncWord = 0x12;
constexpr int8_t kLoraTxPowerDbm = 22;
constexpr uint16_t kLoraPreambleLen = 8;
constexpr float kLoraTcxoVoltage = 1.8f;
constexpr uint32_t kLoraTxTimeoutMs = 250;

// SD SPI (FSPI, CARD1): Physically isolated from LoRa SPI.
constexpr int kPinSdSck = 8;
constexpr int kPinSdMiso = 18;
constexpr int kPinSdMosi = 19;
constexpr int kPinSdCs = 20;

// GNSS UART1 (U4 MAX-M10S): Net names are from U4 perspective.
constexpr int kPinGnssRx = 48;  // GPS_TX <- U4.2 TXD via R4
constexpr int kPinGnssTx = 47;  // GPS_RX -> U4.3 RXD via R5
constexpr int kPinGnssPps = 21;
constexpr uint32_t kGnssBaudDefault = 115200;

// Peer UART2 (U1 <-> U15): Crossed at Backup (U15 RX=13, TX=14).
constexpr int kPinPeerTx = 5;
constexpr int kPinPeerRx = 6;
constexpr uint32_t kPeerUartBaud = 230400;

// Safety & recovery outputs (gated by compile-time BUILD_SAFETY_*).
constexpr int kPinMainSafe = 2;       // Active-LOW = SAFE (key inserted).
constexpr int kPinReleaseMain = 7;    // MOSFET power gate for CO2 #1 servo.
constexpr int kPinPwmMain = 3;        // 50 Hz servo PWM for CO2 #1.

// Auxiliary peripherals.
constexpr int kPinBatteryAdc = 1;     // ADC_IN voltage divider.
// power_Rev2 J_VBAT_SENSE (R26=1k series) -> main_Rev2 CN4 -> R13=33k / R18=15k:
// (1+33+15)/15 = 49/15 = 3.2667x (8.4 V pack -> 2.571 V at ADC_IN).
constexpr float kBatteryDividerScale = 3.2667f;
constexpr int kPinBuzzer = 17;        // Electromagnetic buzzer (2.7 kHz).
constexpr int kPinWaterSense = 15;    // Pulsed water detection input.
constexpr int kPinWaterPower = 16;    // Pulsed water detection drive.
constexpr int kPinMagSwitch = 4;      // Reed switch input (mag_sen).
constexpr int kPinDs3231Sqw = 9;
constexpr int kPinDs3231Rst = 10;

// Mission identity constants (must match Backup U15).
constexpr uint16_t kMissionCfgRev = 1;
constexpr uint32_t kManifestHash32 = 0x524B3237U;  // "RK27"
constexpr uint8_t kGnssExpectedCfgId = 1;

// Camera sync pulse widths (ms) sent over MCP23017 GPA1/GPA0 -> CAM GPIO13.
constexpr uint16_t kCamPulseArmMs = 100;
constexpr uint16_t kCamPulseLiftoffMs = 250;
constexpr uint16_t kCamPulseDrogueMs = 500;

// NON-FLIGHT BENCH ONLY PSK: Must be provisioned securely before any flight use.
constexpr uint8_t kBenchCommandPsk[16] = {
    0x52, 0x4B, 0x32, 0x37, 0x5F, 0x42, 0x45, 0x4E,
    0x43, 0x48, 0x5F, 0x50, 0x53, 0x4B, 0x5F, 0x31,
};
constexpr size_t kBenchCommandPskLen = sizeof(kBenchCommandPsk);

// Compile-time LEDC channel separation.
constexpr uint8_t kLedcChServo = 0;   // Reserved for CO2 #1 servo PWM.
constexpr uint8_t kLedcChBuzzer = 2;  // Independent channel for buzzer tone.

inline core::MissionConfigIdentity missionIdentity() {
  core::MissionConfigIdentity id;
  id.mission_cfg_rev = kMissionCfgRev;
  id.manifest_hash32 = kManifestHash32;
  id.gnss_expected_cfg_id = kGnssExpectedCfgId;
  return id;
}

}  // namespace board
}  // namespace rocket
