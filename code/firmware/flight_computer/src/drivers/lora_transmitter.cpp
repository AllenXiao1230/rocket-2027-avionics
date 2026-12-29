#include "drivers/lora_transmitter.h"

#include <Arduino.h>

namespace rocket {
namespace drivers {

namespace {

volatile bool g_tx_done_flag = false;

#if defined(ESP32)
void IRAM_ATTR onPacketSentIsr() {
#else
void onPacketSentIsr() {
#endif
  g_tx_done_flag = true;
}

}  // namespace

LoraTransmitter::LoraTransmitter(SPIClass &spi,
                                 const LoraTransmitterConfig &config)
    : spi_(spi),
      config_(config),
      module_(config.pins.chip_select,
              config.pins.dio1,
              config.pins.reset,
              config.pins.busy,
              spi,
              SPISettings(2000000, MSBFIRST, SPI_MODE0)),
      radio_(&module_),
      ready_(false),
      tx_in_progress_(false),
      tx_start_ms_(0),
      pending_post_mode_(LoraPostTransmitMode::kStandby),
      last_status_code_(RADIOLIB_ERR_NONE) {}

bool LoraTransmitter::begin() {
  ready_ = false;
  tx_in_progress_ = false;
  g_tx_done_flag = false;

  pinMode(config_.pins.chip_select, OUTPUT);
  digitalWrite(config_.pins.chip_select, HIGH);
  if (config_.pins.reset >= 0) {
    pinMode(config_.pins.reset, OUTPUT);
    digitalWrite(config_.pins.reset, HIGH);
  }
  if (config_.pins.busy >= 0) {
    pinMode(config_.pins.busy, INPUT);
  }
  if (config_.pins.dio1 >= 0) {
    pinMode(config_.pins.dio1, INPUT);
  }

  spi_.begin(config_.pins.sck,
             config_.pins.miso,
             config_.pins.mosi,
             config_.pins.chip_select);

  // E22-900M22S uses an internal DC-DC regulator (useRegulatorLDO=false)
  // and 1.8 V TCXO on DIO3.
  last_status_code_ = radio_.begin(config_.phy.frequency_mhz,
                                   config_.phy.signal_bandwidth_khz,
                                   config_.phy.spreading_factor,
                                   config_.phy.coding_rate_denominator,
                                   config_.phy.sync_word,
                                   config_.phy.transmit_power_dbm,
                                   config_.phy.preamble_symbols,
                                   config_.phy.tcxo_voltage,
                                   false);
  if (last_status_code_ != RADIOLIB_ERR_NONE) {
    return false;
  }

  radio_.setCRC(config_.phy.payload_crc_enabled);
  radio_.invertIQ(config_.phy.inverted_iq);

  if (config_.pins.tx_enable >= 0 || config_.pins.rx_enable >= 0) {
    radio_.setDio2AsRfSwitch(false);
    radio_.setRfSwitchPins(
        config_.pins.rx_enable >= 0 ? config_.pins.rx_enable : RADIOLIB_NC,
        config_.pins.tx_enable >= 0 ? config_.pins.tx_enable : RADIOLIB_NC);
  } else {
    radio_.setDio2AsRfSwitch(true);
  }

  radio_.setPacketSentAction(onPacketSentIsr);
  radio_.standby();

  ready_ = true;
  return true;
}

void LoraTransmitter::end() {
  if (ready_) {
    if (tx_in_progress_) {
      radio_.finishTransmit();
    }
    radio_.clearPacketSentAction();
    radio_.standby();
  }
  tx_in_progress_ = false;
  g_tx_done_flag = false;
  ready_ = false;
}

LoraTransmitResult LoraTransmitter::startSend(
    const uint8_t *payload,
    size_t length,
    uint32_t now_ms,
    LoraPostTransmitMode post_transmit_mode) {
  if (!ready_) {
    return LoraTransmitResult::kNotReady;
  }
  if (tx_in_progress_) {
    return LoraTransmitResult::kBusy;
  }
  if (payload == nullptr || length == 0) {
    return LoraTransmitResult::kInvalidPayload;
  }
  if (length > kMaximumPayloadLength) {
    return LoraTransmitResult::kPayloadTooLarge;
  }

  g_tx_done_flag = false;
  pending_post_mode_ = post_transmit_mode;
  last_status_code_ =
      radio_.startTransmit(const_cast<uint8_t *>(payload), length);
  if (last_status_code_ != RADIOLIB_ERR_NONE) {
    restoreMode(post_transmit_mode);
    return LoraTransmitResult::kStartFailed;
  }

  tx_in_progress_ = true;
  tx_start_ms_ = now_ms;
  return LoraTransmitResult::kStarted;
}

LoraPollStatus LoraTransmitter::poll(uint32_t now_ms) {
  if (!ready_ || !tx_in_progress_) {
    return LoraPollStatus::kIdle;
  }

  if (g_tx_done_flag) {
    g_tx_done_flag = false;
    last_status_code_ = radio_.finishTransmit();
    tx_in_progress_ = false;
    restoreMode(pending_post_mode_);
    return LoraPollStatus::kCompleted;
  }

  const uint32_t timeout_ms = config_.phy.transmit_timeout_ms > 0
                                  ? config_.phy.transmit_timeout_ms
                                  : 250U;
  if ((now_ms - tx_start_ms_) >= timeout_ms) {
    radio_.finishTransmit();
    radio_.standby();
    tx_in_progress_ = false;
    g_tx_done_flag = false;
    return LoraPollStatus::kTimedOut;
  }

  return LoraPollStatus::kInProgress;
}

bool LoraTransmitter::enterStandby() {
  if (!ready_) {
    return false;
  }
  radio_.standby();
  return true;
}

bool LoraTransmitter::enterReceiveContinuous() {
  if (!ready_) {
    return false;
  }
  return radio_.startReceive() == RADIOLIB_ERR_NONE;
}

void LoraTransmitter::restoreMode(LoraPostTransmitMode mode) {
  if (mode == LoraPostTransmitMode::kReceiveContinuous) {
    radio_.startReceive();
  } else {
    radio_.standby();
  }
}

}  // namespace drivers
}  // namespace rocket
