#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <RadioLib.h>
#include <SPI.h>
#include <TelemetryProtocol.h>

// Production LoRa downlink receiver (SX1262 / E22-900M22S).
//
// The USB serial stream is a transparent binary transport for validated
// telemetry frames. Do not print diagnostics to Serial: any text would corrupt
// the ground station stream parser.

namespace {

constexpr uint32_t kSerialBaud = 115200;

// SX1262 SPI & control pins (kLoRaBusy reuses legacy DIO0 GPIO6 slot).
constexpr int kLoRaSck = 9;
constexpr int kLoRaMiso = 10;
constexpr int kLoRaMosi = 11;
constexpr int kLoRaNss = 12;
constexpr int kLoRaBusy = 6;
constexpr int kLoRaDio1 = 5;
constexpr int kLoRaReset = 7;
#ifndef LORA_TXEN
constexpr int kLoRaTxEn = -1;
#else
constexpr int kLoRaTxEn = LORA_TXEN;
#endif
#ifndef LORA_RXEN
constexpr int kLoRaRxEn = -1;
#else
constexpr int kLoRaRxEn = LORA_RXEN;
#endif

constexpr int kStatusLedPin = 48;
constexpr int kStatusLedCount = 1;

// Must match flight_computer pin_map.h (E22-900M22S / 921.5 MHz / 500 kHz / SF8).
constexpr float kLoRaFrequencyMhz = 921.5f;
constexpr uint8_t kLoRaSyncWord = 0x12;
constexpr float kLoRaBandwidthKhz = 500.0f;
constexpr uint8_t kLoRaSpreadingFactor = 8;
constexpr uint8_t kLoRaCodingRateDenominator = 5;
constexpr uint16_t kLoRaPreambleSymbols = 8;
constexpr int8_t kLoRaTxPowerDbm = 22;
constexpr float kLoRaTcxoVoltage = 1.8f;

constexpr uint32_t kRadioRetryMs = 2000;
constexpr uint32_t kLinkTimeoutMs = 3000;

SPIClass radioSpi(FSPI);
Module radioModule(kLoRaNss,
                   kLoRaDio1,
                   kLoRaReset,
                   kLoRaBusy,
                   radioSpi,
                   SPISettings(2000000, MSBFIRST, SPI_MODE0));
SX1262 radio(&radioModule);
Adafruit_NeoPixel statusLed(
    kStatusLedCount, kStatusLedPin, NEO_GRB + NEO_KHZ800);

volatile bool rxDoneFlag = false;
bool radioReady = false;
uint32_t lastRetryMs = 0;
uint32_t lastValidFrameMs = 0;
uint32_t validFrames = 0;
uint32_t rejectedFrames = 0;

void IRAM_ATTR onPacketReceivedIsr() {
  rxDoneFlag = true;
}

void setLed(uint8_t red, uint8_t green, uint8_t blue) {
  statusLed.setPixelColor(0, statusLed.Color(red, green, blue));
  statusLed.show();
}

bool initialiseRadio() {
  rxDoneFlag = false;
  pinMode(kLoRaNss, OUTPUT);
  digitalWrite(kLoRaNss, HIGH);
  pinMode(kLoRaReset, OUTPUT);
  digitalWrite(kLoRaReset, HIGH);
  pinMode(kLoRaBusy, INPUT);
  pinMode(kLoRaDio1, INPUT);

  radioSpi.begin(kLoRaSck, kLoRaMiso, kLoRaMosi, kLoRaNss);

  const int16_t state = radio.begin(kLoRaFrequencyMhz,
                                    kLoRaBandwidthKhz,
                                    kLoRaSpreadingFactor,
                                    kLoRaCodingRateDenominator,
                                    kLoRaSyncWord,
                                    kLoRaTxPowerDbm,
                                    kLoRaPreambleSymbols,
                                    kLoRaTcxoVoltage,
                                    false);
  if (state != RADIOLIB_ERR_NONE) {
    return false;
  }

  radio.setCRC(true);
  radio.invertIQ(false);
  if (kLoRaTxEn >= 0 || kLoRaRxEn >= 0) {
    radio.setDio2AsRfSwitch(false);
    radio.setRfSwitchPins(kLoRaRxEn >= 0 ? kLoRaRxEn : RADIOLIB_NC,
                          kLoRaTxEn >= 0 ? kLoRaTxEn : RADIOLIB_NC);
  } else {
    radio.setDio2AsRfSwitch(true);
  }

  radio.setPacketReceivedAction(onPacketReceivedIsr);
  if (radio.startReceive() != RADIOLIB_ERR_NONE) {
    return false;
  }
  return true;
}

void maintainRadio(uint32_t nowMs) {
  if (radioReady || nowMs - lastRetryMs < kRadioRetryMs) {
    return;
  }
  lastRetryMs = nowMs;
  radioReady = initialiseRadio();
  setLed(radioReady ? 0 : 80, radioReady ? 0 : 0, radioReady ? 24 : 0);
}

void receiveFrame(uint32_t nowMs) {
  if (!rxDoneFlag) {
    return;
  }
  rxDoneFlag = false;

  const size_t packetLength = radio.getPacketLength();
  uint8_t frame[96];
  if (packetLength > 0 && packetLength <= sizeof(frame)) {
    const int16_t status = radio.readData(frame, packetLength);
    if (status == RADIOLIB_ERR_NONE &&
        rocket::protocol::isValidTelemetryV2(frame, packetLength)) {
      Serial.write(frame, packetLength);
      validFrames++;
      lastValidFrameMs = nowMs;
      setLed(0, 48, 0);
    } else {
      rejectedFrames++;
      setLed(48, 0, 32);
    }
  } else {
    rejectedFrames++;
    setLed(48, 0, 32);
  }

  if (radio.startReceive() != RADIOLIB_ERR_NONE) {
    radioReady = false;
    lastRetryMs = nowMs;
  }
}

void updateIdleLed(uint32_t nowMs) {
  if (!radioReady) {
    setLed(80, 0, 0);
  } else if (lastValidFrameMs == 0 ||
             nowMs - lastValidFrameMs > kLinkTimeoutMs) {
    setLed(48, 24, 0);
  }
}

}  // namespace

void setup() {
  Serial.begin(kSerialBaud);

  statusLed.begin();
  statusLed.setBrightness(32);
  setLed(48, 24, 0);

  radioReady = initialiseRadio();
  lastRetryMs = millis();
  setLed(radioReady ? 0 : 80, 0, radioReady ? 24 : 0);
}

void loop() {
  const uint32_t nowMs = millis();
  maintainRadio(nowMs);
  if (radioReady) {
    receiveFrame(nowMs);
  }

  static uint32_t lastLedUpdateMs = 0;
  if (nowMs - lastLedUpdateMs >= 250) {
    lastLedUpdateMs = nowMs;
    updateIdleLed(nowMs);
  }
  delay(1);
}
