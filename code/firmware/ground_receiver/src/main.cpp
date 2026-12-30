#include <Arduino.h>
#include <Adafruit_NeoPixel.h>
#include <CommandV3.h>
#include <RadioLib.h>
#include <SPI.h>
#include <TelemetryProtocol.h>
#include <TelemetryV3.h>
#include <string.h>

#include "board/ground_receiver_pins.h"

// Ground LoRa transceiver (SX1262 / E22-900M22S) for Telemetry v3 (104 B) + v2 (64 B).
//
// FAIL-CLOSED RULE:
//   - USB Serial is a pure binary transport (NO debug prints).
//   - Defaults to downlink-only RX.
//   - A host Command v3 frame (ChallengeReqV3 16 B or SignedCmdV3 34 B) is ONLY
//     transmitted after a fresh valid Telemetry v3 pad frame (<= 2000 ms old)
//     reports TEST, SAFE, or READY. Post-launch frames drop all uplinks.

namespace {

using namespace rocket;
using namespace rocket::receiver;

constexpr uint32_t kSerialBaud = 115200;
constexpr uint32_t kRadioRetryMs = 2000;
constexpr uint32_t kLinkTimeoutMs = 3000;
constexpr uint32_t kPadGateTimeoutMs = 2000;
constexpr uint32_t kTxTimeoutMs = 250;

SPIClass radioSpi(FSPI);
Module radioModule(kLoRaNss,
                   kLoRaDio1,
                   kLoRaReset,
                   kLoRaBusy,
                   radioSpi,
                   SPISettings(2000000, MSBFIRST, SPI_MODE0));
SX1262 radio(&radioModule);
Adafruit_NeoPixel statusLed(1, kStatusLedPin, NEO_GRB + NEO_KHZ800);

volatile bool g_dio1_flag = false;
bool g_radio_ready = false;
bool g_tx_in_progress = false;
uint32_t g_tx_start_ms = 0;
uint32_t g_last_retry_ms = 0;
uint32_t g_last_valid_frame_ms = 0;

// Fail-closed pad-uplink gate state (updated ONLY from verified v3 downlinks).
bool g_have_v3_gate = false;
uint32_t g_last_v3_rx_ms = 0;
uint8_t g_last_v3_boot_id = 0xFF;
uint32_t g_last_v3_seq = 0;
uint8_t g_last_v3_flight_state = static_cast<uint8_t>(protocol::V3FlightState::kAbort);

// Single-slot pending uplink buffer (sent right after next downlink RX slot).
bool g_pending_tx = false;
uint8_t g_pending_tx_buf[40] = {0};
size_t g_pending_tx_len = 0;

// Host serial Command v3 frame accumulator.
uint8_t g_host_buf[48] = {0};
size_t g_host_pos = 0;
size_t g_host_expected = 0;

uint8_t g_last_led_r = 255;
uint8_t g_last_led_g = 255;
uint8_t g_last_led_b = 255;
bool g_turnaround_pending = false;
uint32_t g_turnaround_ready_ms = 0;
constexpr uint32_t kUplinkTurnaroundMs = 10;

void IRAM_ATTR onDio1Isr() {
  g_dio1_flag = true;
}

void setLed(uint8_t r, uint8_t g, uint8_t b) {
  if (r == g_last_led_r && g == g_last_led_g && b == g_last_led_b) {
    return;
  }
  g_last_led_r = r;
  g_last_led_g = g;
  g_last_led_b = b;
  statusLed.setPixelColor(0, statusLed.Color(r, g, b));
  statusLed.show();
}

bool isPadStateAllowed(uint8_t state) {
  return state == static_cast<uint8_t>(protocol::V3FlightState::kTest) ||
         state == static_cast<uint8_t>(protocol::V3FlightState::kSafe) ||
         state == static_cast<uint8_t>(protocol::V3FlightState::kReady) ||
         state == static_cast<uint8_t>(protocol::V3FlightState::kArmed);
}

bool isUplinkGateOpen(uint32_t now_ms) {
  return g_have_v3_gate &&
         (static_cast<uint32_t>(now_ms - g_last_v3_rx_ms) <= kPadGateTimeoutMs) &&
         isPadStateAllowed(g_last_v3_flight_state);
}

bool initialiseRadio() {
  g_dio1_flag = false;
  g_tx_in_progress = false;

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
  if (kForceExternalRfSwitch || kLoRaTxEn >= 0 || kLoRaRxEn >= 0) {
    radio.setDio2AsRfSwitch(false);
    radio.setRfSwitchPins(kLoRaRxEn >= 0 ? kLoRaRxEn : RADIOLIB_NC,
                          kLoRaTxEn >= 0 ? kLoRaTxEn : RADIOLIB_NC);
  } else {
    radio.setDio2AsRfSwitch(true);
  }

  radio.setDio1Action(onDio1Isr);
  return radio.startReceive() == RADIOLIB_ERR_NONE;
}

bool startQueuedUplinkIfAllowed(uint32_t now_ms) {
  if (!g_pending_tx || !g_radio_ready || g_tx_in_progress) {
    return false;
  }
  if (!isUplinkGateOpen(now_ms)) {
    // Fail-closed: discard queued uplink if gate closed or link went stale.
    g_pending_tx = false;
    g_pending_tx_len = 0;
    return false;
  }

  g_dio1_flag = false;
  const int16_t rc = radio.startTransmit(g_pending_tx_buf, g_pending_tx_len);
  g_pending_tx = false;
  g_pending_tx_len = 0;
  if (rc != RADIOLIB_ERR_NONE) {
    (void)radio.startReceive();
    return false;
  }
  g_tx_in_progress = true;
  g_tx_start_ms = now_ms;
  setLed(0, 32, 64);
  return true;
}

void pollHostSerial(uint32_t now_ms) {
  while (Serial.available() > 0) {
    const int ch = Serial.read();
    if (ch < 0) {
      break;
    }
    const uint8_t b = static_cast<uint8_t>(ch);
    if (g_host_pos == 0) {
      if (b == protocol::kCommandV3Sync0) g_host_buf[g_host_pos++] = b;
      continue;
    }
    if (g_host_pos == 1) {
      if (b == protocol::kCommandV3Sync1) {
        g_host_buf[g_host_pos++] = b;
      } else if (b != protocol::kCommandV3Sync0) {
        g_host_pos = 0;
      }
      continue;
    }
    if (g_host_pos == 2) {
      if (b == protocol::kCommandV3Version) {
        g_host_buf[g_host_pos++] = b;
      } else if (b == protocol::kCommandV3Sync0) {
        g_host_buf[0] = b;
        g_host_pos = 1;
      } else {
        g_host_pos = 0;
      }
      continue;
    }
    if (g_host_pos == 3) {
      if (b == protocol::kCmdV3LenChallengeReq || b == protocol::kCmdV3LenSignedCmd) {
        g_host_expected = b;
        g_host_buf[g_host_pos++] = b;
      } else if (b == protocol::kCommandV3Sync0) {
        g_host_buf[0] = b;
        g_host_pos = 1;
      } else {
        g_host_pos = 0;
      }
      continue;
    }
    if (g_host_pos < sizeof(g_host_buf)) {
      g_host_buf[g_host_pos++] = b;
    } else {
      g_host_pos = 0;
      continue;
    }

    if (g_host_pos == g_host_expected) {
      const size_t len = g_host_expected;
      const uint8_t msg_type = g_host_buf[4];
      bool valid = false;
      if (msg_type == protocol::kCmdV3MsgChallengeReq &&
          len == protocol::kCmdV3LenChallengeReq) {
        protocol::ChallengeReqV3 req;
        valid = protocol::decodeChallengeReqV3(g_host_buf, len, &req);
      } else if (msg_type == protocol::kCmdV3MsgSignedCmd &&
                 len == protocol::kCmdV3LenSignedCmd) {
        protocol::SignedCmdV3 cmd;
        valid = protocol::decodeSignedCmdV3(g_host_buf, len, &cmd);
      }

      if (valid && isUplinkGateOpen(now_ms) && !g_pending_tx) {
        memcpy(g_pending_tx_buf, g_host_buf, len);
        g_pending_tx_len = len;
        g_pending_tx = true;
      }
      g_host_pos = 0;
      g_host_expected = 0;
    }
  }
}

bool isAcceptedDownlinkFrame(const uint8_t *frame, size_t len, uint32_t now_ms) {
  if (protocol::isValidTelemetryV3(frame, len)) {
    protocol::TelemetryV3Fields f;
    if (protocol::decodeTelemetryV3(frame, len, &f) &&
        f.fc_id == static_cast<uint8_t>(protocol::V3FcId::kMain)) {
      const bool same_boot = g_have_v3_gate && (f.boot_session_id == g_last_v3_boot_id);
      const bool is_fresh_seq =
          !same_boot ||
          (static_cast<uint32_t>(f.sequence - g_last_v3_seq) > 0U &&
           static_cast<uint32_t>(f.sequence - g_last_v3_seq) < 0x80000000U);
      if (is_fresh_seq) {
        g_have_v3_gate = true;
        g_last_v3_boot_id = f.boot_session_id;
        g_last_v3_seq = f.sequence;
        g_last_v3_rx_ms = now_ms;
        g_last_v3_flight_state = f.flight_state;
      }
    }
    return true;
  }
  if (protocol::isValidTelemetryV2(frame, len)) {
    return true;
  }
  if (len == protocol::kCmdV3LenChallengeResp) {
    protocol::ChallengeRespV3 resp;
    return protocol::decodeChallengeRespV3(frame, len, &resp);
  }
  if (len == protocol::kCmdV3LenDualAck) {
    protocol::DualAckV3 ack;
    return protocol::decodeDualAckV3(frame, len, &ack);
  }
  return false;
}

void pollRadio(uint32_t now_ms) {
  if (!g_radio_ready) {
    if (static_cast<uint32_t>(now_ms - g_last_retry_ms) >= kRadioRetryMs) {
      g_last_retry_ms = now_ms;
      g_radio_ready = initialiseRadio();
      setLed(g_radio_ready ? 0 : 80, 0, g_radio_ready ? 24 : 0);
    }
    return;
  }

  if (g_tx_in_progress) {
    if (g_dio1_flag) {
      g_dio1_flag = false;
      (void)radio.finishTransmit();
      g_tx_in_progress = false;
      if (radio.startReceive() != RADIOLIB_ERR_NONE) {
        g_radio_ready = false;
        g_last_retry_ms = now_ms;
      }
    } else if (static_cast<uint32_t>(now_ms - g_tx_start_ms) >= kTxTimeoutMs) {
      (void)radio.finishTransmit();
      g_tx_in_progress = false;
      if (radio.startReceive() != RADIOLIB_ERR_NONE) {
        g_radio_ready = false;
        g_last_retry_ms = now_ms;
      }
    }
    return;
  }

  if (g_turnaround_pending &&
      static_cast<int32_t>(now_ms - g_turnaround_ready_ms) >= 0) {
    g_turnaround_pending = false;
    if (startQueuedUplinkIfAllowed(now_ms)) {
      return;
    }
  }

  if (!g_dio1_flag) {
    return;
  }
  g_dio1_flag = false;

  const size_t pkt_len = radio.getPacketLength();
  uint8_t frame[128];
  bool forwarded = false;
  if (pkt_len > 0 && pkt_len <= sizeof(frame)) {
    const int16_t rc = radio.readData(frame, pkt_len);
    if (rc == RADIOLIB_ERR_NONE && isAcceptedDownlinkFrame(frame, pkt_len, now_ms)) {
      if (Serial.availableForWrite() >= static_cast<int>(pkt_len)) {
        Serial.write(frame, pkt_len);
      }
      g_last_valid_frame_ms = now_ms;
      forwarded = true;
      setLed(0, 48, 0);
    } else {
      setLed(48, 0, 32);
    }
  } else {
    setLed(48, 0, 32);
  }

  // Schedule a non-blocking 10 ms turnaround before transmitting uplink so
  // Main finishes switching from TX into its pad RX window (avoids collision).
  if (forwarded && g_pending_tx && isUplinkGateOpen(now_ms)) {
    g_turnaround_pending = true;
    g_turnaround_ready_ms = now_ms + kUplinkTurnaroundMs;
  }
  if (radio.startReceive() != RADIOLIB_ERR_NONE) {
    g_radio_ready = false;
    g_last_retry_ms = now_ms;
  }
}

void updateIdleLed(uint32_t now_ms) {
  if (!g_radio_ready) {
    setLed(80, 0, 0);
  } else if (g_last_valid_frame_ms == 0 ||
             static_cast<uint32_t>(now_ms - g_last_valid_frame_ms) > kLinkTimeoutMs) {
    setLed(48, 24, 0);
  }
}

}  // namespace

void setup() {
  Serial.begin(kSerialBaud);
  Serial.setDebugOutput(false);

  statusLed.begin();
  statusLed.setBrightness(32);
  setLed(48, 24, 0);

  g_radio_ready = initialiseRadio();
  g_last_retry_ms = millis();
  setLed(g_radio_ready ? 0 : 80, 0, g_radio_ready ? 24 : 0);
}

void loop() {
  const uint32_t now_ms = millis();
  pollHostSerial(now_ms);
  pollRadio(now_ms);

  static uint32_t last_led_ms = 0;
  if (static_cast<uint32_t>(now_ms - last_led_ms) >= 250) {
    last_led_ms = now_ms;
    updateIdleLed(now_ms);
  }
  delay(1);
}
