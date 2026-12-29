#include "drivers/lora_sx1262.h"

#include <Arduino.h>

#include "board/main_rev2_pins.h"

namespace rocket {
namespace drivers {

namespace {

volatile bool g_dio1_flag = false;

void IRAM_ATTR onDio1Isr() {
  g_dio1_flag = true;
}

}  // namespace

LoraSx1262Driver::LoraSx1262Driver()
    : spi_(HSPI),
      module_(board::kPinLoraNss,
              board::kPinLoraDio1,
              board::kPinLoraNrst,
              board::kPinLoraBusy,
              spi_,
              SPISettings(2000000, MSBFIRST, SPI_MODE0)),
      radio_(&module_) {}

bool LoraSx1262Driver::begin() {
  ready_ = false;
  tx_active_ = false;
  rx_active_ = false;
  g_dio1_flag = false;

  pinMode(board::kPinLoraNss, OUTPUT);
  digitalWrite(board::kPinLoraNss, HIGH);
  pinMode(board::kPinLoraNrst, OUTPUT);
  digitalWrite(board::kPinLoraNrst, HIGH);
  pinMode(board::kPinLoraBusy, INPUT);
  pinMode(board::kPinLoraDio1, INPUT);

  spi_.begin(board::kPinLoraSck,
             board::kPinLoraMiso,
             board::kPinLoraMosi,
             board::kPinLoraNss);

  last_status_ = radio_.begin(board::kLoraFreqMhz,
                              board::kLoraBwKhz,
                              board::kLoraSf,
                              board::kLoraCrDenom,
                              board::kLoraSyncWord,
                              board::kLoraTxPowerDbm,
                              board::kLoraPreambleLen,
                              board::kLoraTcxoVoltage,
                              false);  // E22-900M22S uses internal DC-DC regulator
  if (last_status_ != RADIOLIB_ERR_NONE) {
    return false;
  }

  radio_.setCRC(true);
  radio_.invertIQ(false);
  // Mandatory on E22-900M22S: external TXEN/RXEN RF switch, never DIO2.
  radio_.setDio2AsRfSwitch(false);
  radio_.setRfSwitchPins(board::kPinLoraRxEn, board::kPinLoraTxEn);
  radio_.setDio1Action(onDio1Isr);
  radio_.standby();

  ready_ = true;
  return true;
}

bool LoraSx1262Driver::startTransmit(const uint8_t *data, size_t len, uint32_t now_ms) {
  if (!ready_ || tx_active_ || data == nullptr || len == 0 || len > 255) {
    return false;
  }
  rx_active_ = false;
  g_dio1_flag = false;
  last_status_ = radio_.startTransmit(const_cast<uint8_t *>(data), len);
  if (last_status_ != RADIOLIB_ERR_NONE) {
    radio_.standby();
    return false;
  }
  tx_active_ = true;
  tx_start_ms_ = now_ms;
  return true;
}

bool LoraSx1262Driver::enterReceive(bool rx_window_allowed) {
  if (!ready_ || tx_active_) {
    return false;
  }
  if (!rx_window_allowed) {
    standby();
    return false;
  }
  if (rx_active_) {
    return true;
  }
  g_dio1_flag = false;
  last_status_ = radio_.startReceive();
  if (last_status_ != RADIOLIB_ERR_NONE) {
    rx_active_ = false;
    return false;
  }
  rx_active_ = true;
  return true;
}

void LoraSx1262Driver::standby() {
  if (ready_) {
    if (tx_active_) {
      radio_.finishTransmit();
    }
    radio_.standby();
  }
  tx_active_ = false;
  rx_active_ = false;
  g_dio1_flag = false;
}

LoraEvent LoraSx1262Driver::poll(uint32_t now_ms,
                                 bool rx_window_allowed,
                                 uint8_t *rx_buf,
                                 size_t rx_cap,
                                 size_t *out_rx_len) {
  if (out_rx_len != nullptr) {
    *out_rx_len = 0;
  }
  if (!ready_) {
    return LoraEvent::kNone;
  }

  if (tx_active_) {
    if (g_dio1_flag) {
      g_dio1_flag = false;
      last_status_ = radio_.finishTransmit();
      tx_active_ = false;
      if (rx_window_allowed) {
        (void)enterReceive(true);
      } else {
        radio_.standby();
      }
      return LoraEvent::kTxDone;
    }
    if (core::elapsedMs(now_ms, tx_start_ms_) >= board::kLoraTxTimeoutMs) {
      radio_.finishTransmit();
      radio_.standby();
      tx_active_ = false;
      return LoraEvent::kTxTimeout;
    }
    return LoraEvent::kNone;
  }

  if (!rx_window_allowed && rx_active_) {
    // Post-launch RX hard-disable (ADR-0016).
    standby();
    return LoraEvent::kNone;
  }

  if (rx_active_ && g_dio1_flag) {
    g_dio1_flag = false;
    const size_t pkt_len = radio_.getPacketLength();
    if (pkt_len > 0 && pkt_len <= rx_cap && rx_buf != nullptr) {
      last_status_ = radio_.readData(rx_buf, pkt_len);
      last_rssi_dbm_ = radio_.getRSSI();
      rx_active_ = false;
      if (rx_window_allowed) {
        (void)enterReceive(true);
      } else {
        radio_.standby();
      }
      if (last_status_ == RADIOLIB_ERR_NONE) {
        if (out_rx_len != nullptr) {
          *out_rx_len = pkt_len;
        }
        return LoraEvent::kRxPacket;
      }
    } else {
      rx_active_ = false;
      if (rx_window_allowed) {
        (void)enterReceive(true);
      } else {
        radio_.standby();
      }
    }
  }
  return LoraEvent::kNone;
}

}  // namespace drivers
}  // namespace rocket
