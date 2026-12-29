#pragma once

#include <stddef.h>
#include <stdint.h>

#include <RadioLib.h>
#include <SPI.h>

namespace rocket {
namespace drivers {

struct LoraPins {
  int sck;
  int miso;
  int mosi;
  int chip_select;
  int reset;
  int busy;
  int dio1;
  int tx_enable;
  int rx_enable;
};

struct LoraPhyConfig {
  float frequency_mhz;
  float signal_bandwidth_khz;
  uint8_t spreading_factor;
  uint8_t coding_rate_denominator;
  uint16_t preamble_symbols;
  uint8_t sync_word;
  int8_t transmit_power_dbm;
  float tcxo_voltage;
  uint32_t transmit_timeout_ms;
  bool payload_crc_enabled;
  bool inverted_iq;
};

struct LoraTransmitterConfig {
  LoraPins pins;
  LoraPhyConfig phy;
};

enum class LoraPostTransmitMode : uint8_t {
  kStandby = 0,
  kReceiveContinuous = 1,
};

enum class LoraTransmitResult : uint8_t {
  kStarted = 0,
  kNotReady,
  kBusy,
  kInvalidPayload,
  kPayloadTooLarge,
  kStartFailed,
};

enum class LoraPollStatus : uint8_t {
  kIdle = 0,
  kInProgress,
  kCompleted,
  kTimedOut,
};

// Non-blocking SX1262 hardware transport (E22-900M22S target).
// Never blocks the 20 ms flight control loop; callers invoke startSend() and
// advance completion/timeout handling via poll(now_ms).
class LoraTransmitter {
 public:
  static const size_t kMaximumPayloadLength = 255;

  LoraTransmitter(SPIClass &spi, const LoraTransmitterConfig &config);

  bool begin();
  void end();

  // Starts an asynchronous packet transmission and returns immediately.
  LoraTransmitResult startSend(
      const uint8_t *payload,
      size_t length,
      uint32_t now_ms,
      LoraPostTransmitMode post_transmit_mode =
          LoraPostTransmitMode::kStandby);

  // Checks DIO1 completion flag or timeout without blocking.
  LoraPollStatus poll(uint32_t now_ms);

  bool isTransmitting() const { return tx_in_progress_; }
  bool enterStandby();
  bool enterReceiveContinuous();

  bool ready() const { return ready_; }
  int16_t lastStatusCode() const { return last_status_code_; }
  const LoraTransmitterConfig &config() const { return config_; }

 private:
  void restoreMode(LoraPostTransmitMode mode);

  SPIClass &spi_;
  LoraTransmitterConfig config_;
  Module module_;
  SX1262 radio_;
  bool ready_;
  bool tx_in_progress_;
  uint32_t tx_start_ms_;
  LoraPostTransmitMode pending_post_mode_;
  int16_t last_status_code_;
};

}  // namespace drivers
}  // namespace rocket
