#pragma once

// Rocket 2027 flight-computer PCB pin map.
//
// Keep all physical pin ownership here. Logic modules must receive values
// through snapshots/interfaces rather than including this board header.

#define I2C_A_SDA 20
#define I2C_A_SCL 19
#define I2C_B_SDA 9
#define I2C_B_SCL 10

#define UART_GPS_TX 35
#define UART_GPS_RX 45
#define UART_GPS_PPS 47
#define UART_GPS_BAUD 230400

#define UART_SUB_TX 17
#define UART_SUB_RX 18
#define UART_SUB_BAUD 115200

// SX1262 (E22-900M22S) SPI and control pins.
// Bench/DevKit defaults retain the legacy GPIO layout (LORA_BUSY reuses the
// former DIO0 GPIO37 slot). On main_Rev2 PCB (PCB/rocket_main_smd_Rev2.eprj2),
// U1 maps LORA_NSS=35, LORA_SCK=36, LORA_MOSI=37, LORA_MISO=38, LORA_NRST=39,
// LORA_BUSY=40, LORA_DIO1=41, LORA_TXEN=42, LORA_RXEN=45 (with 10k pull-down R76).
// Override LORA_TXEN / LORA_RXEN via build_flags for Rev2 boards.
#define LORA_SCK 42
#define LORA_MISO 41
#define LORA_MOSI 40
#define LORA_NSS 39
#define LORA_RST 38
#define LORA_BUSY 37
#define LORA_DIO1 36
#ifndef LORA_TXEN
#define LORA_TXEN -1
#endif
#ifndef LORA_RXEN
#define LORA_RXEN -1
#endif

// 2027 Taiwan Cup Main RF baseline (E22-900M22S / SX1262):
// - 921.5 MHz avoids Official GPS Tracker band (923.75-924.0 MHz).
// - 500 kHz BW satisfies NCC LP0002 >= 500 kHz digital modulation rule.
// - SF8 / CR 4/5 / 22 dBm gives ~62.6 ms airtime for 64 B (>= 3 Hz telemetry).
#define LORA_FREQ_MHZ 921.5f
#define LORA_BW_KHZ 500.0f
#define LORA_SF 8
#define LORA_CR 5
#define LORA_SYNC_WORD 0x12
#define LORA_TX_POWER 22
#define LORA_PREAMBLE_LEN 8
#define LORA_TCXO_VOLTAGE 1.8f
#define LORA_TX_TIMEOUT_MS 250

#define SD_CS 11
#define SD_MOSI 12
#define SD_SCK 13
#define SD_MISO 14

#define BUZZER_PIN 8
#define BUZZER_CH 0
#define BUZZER_RES 10

#define WS2812_PIN 48
#define WS2812_COUNT 1

#define BATTERY_ADC_PIN 4
#define DS3231_SQW_PIN 3
#define WATER_DETECT_PIN 15
#define SAFETY_SWITCH_PIN 21

// ObserveOnly outputs: these remain inactive in Rocket 2027.
#define SEPARATION_SERVO_PIN 16
#define CAMERA_A_TRIGGER_PIN 5
#define CAMERA_B_TRIGGER_PIN 6
