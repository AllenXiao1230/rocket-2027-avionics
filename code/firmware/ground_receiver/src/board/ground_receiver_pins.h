#pragma once

#include <stdint.h>

namespace rocket {
namespace receiver {

// Radio PHY must match main_flight_computer (E22-900M22S / 921.5 MHz / 500 kHz / SF8).
constexpr float kLoRaFrequencyMhz = 921.5f;
constexpr uint8_t kLoRaSyncWord = 0x12;
constexpr float kLoRaBandwidthKhz = 500.0f;
constexpr uint8_t kLoRaSpreadingFactor = 8;
constexpr uint8_t kLoRaCodingRateDenominator = 5;
constexpr uint16_t kLoRaPreambleSymbols = 8;
constexpr int8_t kLoRaTxPowerDbm = 22;
constexpr float kLoRaTcxoVoltage = 1.8f;

#if defined(GROUND_TERMINAL_REV2)
// Ground_Terminal_Rev2: ESP32-S3 SuperMini p1..p9 -> E22-900M22S
// (DIO1, BUSY, NRST, MISO, MOSI, SCK, NSS, TXEN, RXEN).
// VERIFY against physical PCB silkscreen before first flash; override via -D if needed.
#ifndef LORA_DIO1
#define LORA_DIO1 1
#endif
#ifndef LORA_BUSY
#define LORA_BUSY 2
#endif
#ifndef LORA_RST
#define LORA_RST 3
#endif
#ifndef LORA_MISO
#define LORA_MISO 4
#endif
#ifndef LORA_MOSI
#define LORA_MOSI 5
#endif
#ifndef LORA_SCK
#define LORA_SCK 6
#endif
#ifndef LORA_NSS
#define LORA_NSS 7
#endif
#ifndef LORA_TXEN
#define LORA_TXEN 8
#endif
#ifndef LORA_RXEN
#define LORA_RXEN 9
#endif
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN 48
#endif
constexpr bool kForceExternalRfSwitch = true;
#else
// Legacy ESP32-S3-DevKitC-1 ground receiver pinout.
#ifndef LORA_SCK
#define LORA_SCK 9
#endif
#ifndef LORA_MISO
#define LORA_MISO 10
#endif
#ifndef LORA_MOSI
#define LORA_MOSI 11
#endif
#ifndef LORA_NSS
#define LORA_NSS 12
#endif
#ifndef LORA_BUSY
#define LORA_BUSY 6
#endif
#ifndef LORA_DIO1
#define LORA_DIO1 5
#endif
#ifndef LORA_RST
#define LORA_RST 7
#endif
#ifndef LORA_TXEN
#define LORA_TXEN -1
#endif
#ifndef LORA_RXEN
#define LORA_RXEN -1
#endif
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN 48
#endif
constexpr bool kForceExternalRfSwitch = false;
#endif

constexpr int kLoRaSck = LORA_SCK;
constexpr int kLoRaMiso = LORA_MISO;
constexpr int kLoRaMosi = LORA_MOSI;
constexpr int kLoRaNss = LORA_NSS;
constexpr int kLoRaBusy = LORA_BUSY;
constexpr int kLoRaDio1 = LORA_DIO1;
constexpr int kLoRaReset = LORA_RST;
constexpr int kLoRaTxEn = LORA_TXEN;
constexpr int kLoRaRxEn = LORA_RXEN;
constexpr int kStatusLedPin = STATUS_LED_PIN;

}  // namespace receiver
}  // namespace rocket
