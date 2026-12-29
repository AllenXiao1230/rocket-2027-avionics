#pragma once

#include <RadioLib.h>
#include <SPI.h>
#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace drivers {

enum class LoraEvent : uint8_t {
  kNone = 0,
  kTxDone = 1,
  kTxTimeout = 2,
  kRxPacket = 3,
};

// Non-blocking half-duplex SX1262 driver for E22-900M22S on main_Rev2.
// Enforces external RF switch pins (DIO2 off, RXEN=45, TXEN=42) and refuses
// RX mode whenever post-launch lockout is asserted (ADR-0016).
class LoraSx1262Driver {
 public:
  LoraSx1262Driver();

  bool begin();
  bool startTransmit(const uint8_t *data, size_t len, uint32_t now_ms);
  bool enterReceive(bool rx_window_allowed);
  void standby();

  LoraEvent poll(uint32_t now_ms,
                 bool rx_window_allowed,
                 uint8_t *rx_buf,
                 size_t rx_cap,
                 size_t *out_rx_len);

  bool isReady() const { return ready_; }
  bool isTransmitting() const { return tx_active_; }
  bool isReceiving() const { return rx_active_; }
  int16_t lastStatus() const { return last_status_; }
  float lastRssiDbm() const { return last_rssi_dbm_; }

 private:
  SPIClass spi_;
  Module module_;
  SX1262 radio_;

  bool ready_ = false;
  bool tx_active_ = false;
  bool rx_active_ = false;
  uint32_t tx_start_ms_ = 0;
  int16_t last_status_ = RADIOLIB_ERR_NONE;
  float last_rssi_dbm_ = 0.0f;
};

}  // namespace drivers
}  // namespace rocket
