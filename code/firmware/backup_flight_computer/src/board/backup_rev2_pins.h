#pragma once

#include <stddef.h>
#include <stdint.h>

#include "attestation/attestation_manager.h"

namespace rocket {
namespace board {

// Verified main_Rev2 pinout for Backup Flight Computer (U15: ESP32-S3-WROOM-1-N16R2 / C2913205).
// Matches docs/FIRMWARE_V3_ARCHITECTURE_PLAN.md §3.2 and §3.3.

// USB-UART0 (U14 CP2102N): binary protocol only; NO debug prints on Serial.
constexpr uint32_t kUsbSerialBaud = 115200;

// I2C_B (Wire): Independent Backup sensor bus (no DS3231 collision).
constexpr int kPinI2cBScl = 11;
constexpr int kPinI2cBSda = 12;
constexpr uint32_t kI2cBClockPrimaryHz = 400000;
constexpr uint32_t kI2cBClockFallbackHz = 100000;
constexpr uint16_t kI2cTimeoutMs = 20;

constexpr uint8_t kAddrIcm42688 = 0x68;  // U18 AP_AD0 tied to GND (no DS3231 on I2C_B).
constexpr uint8_t kAddrBmp580 = 0x46;    // U22 SDO tied to GND.
constexpr int kPinIcmInt1B = 47;         // ICM_INT1_B direct input.

// SD SPI (FSPI, CARD2): Independent microSD card.
constexpr int kPinSdSck = 8;
constexpr int kPinSdMiso = 18;
constexpr int kPinSdMosi = 19;
constexpr int kPinSdCs = 20;

// GNSS UART1 (RX-Only): Receives U4.2 TXD via R4+R75. NEVER drive TX!
constexpr int kPinGnssRx = 48;
constexpr int kPinGnssTx = -1;
constexpr uint32_t kGnssBaudDefault = 115200;

// Peer UART2 (CRITICAL CROSS relative to Main U1):
//   Main U1 TX=5 -> net "TX" -> Backup U15 RX=13
//   Main U1 RX=6 <- net "RX" <- Backup U15 TX=14
constexpr int kPinPeerRx = 13;
constexpr int kPinPeerTx = 14;
constexpr uint32_t kPeerUartBaud = 230400;

// Safety & recovery outputs (gated by compile-time BUILD_SAFETY_*).
constexpr int kPinBackupSafe = 17;      // Active-LOW = SAFE (key inserted).
constexpr int kPinReleaseBackup = 21;   // MOSFET power gate for CO2 #2 servo.
constexpr int kPinPwmBackup = 42;       // 50 Hz servo PWM for CO2 #2.

constexpr uint8_t kLedcChServo = 0;

// Mission identity constants (must match Main U1).
constexpr uint16_t kMissionCfgRev = 1;
constexpr uint32_t kManifestHash32 = 0x524B3237U;  // "RK27"
constexpr uint8_t kGnssExpectedCfgId = 1;

// NON-FLIGHT BENCH ONLY PSK: Must match Main U1 for bench Dual Acceptance testing.
constexpr uint8_t kBenchCommandPsk[16] = {
    0x52, 0x4B, 0x32, 0x37, 0x5F, 0x42, 0x45, 0x4E,
    0x43, 0x48, 0x5F, 0x50, 0x53, 0x4B, 0x5F, 0x31,
};
constexpr size_t kBenchCommandPskLen = sizeof(kBenchCommandPsk);

inline core::MissionConfigIdentity missionIdentity() {
  core::MissionConfigIdentity id;
  id.mission_cfg_rev = kMissionCfgRev;
  id.manifest_hash32 = kManifestHash32;
  id.gnss_expected_cfg_id = kGnssExpectedCfgId;
  return id;
}

}  // namespace board
}  // namespace rocket
