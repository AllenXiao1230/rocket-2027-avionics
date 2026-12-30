#pragma once

#include <HardwareSerial.h>
#include <stddef.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace comms {

enum class PeerRxEventType : uint8_t {
  kNone = 0,
  kHeartbeat = 1,
  kChallengeNonceAck = 2,
  kCommandDecisionAck = 3,
};

struct PeerChallengeNonceAck {
  uint32_t session_id = 0;
  uint8_t backup_nonce[8] = {0};
};

struct PeerCommandDecisionAck {
  uint32_t session_id = 0;
  uint8_t status = 0;
  uint16_t reject_bits = 0;
  uint8_t backup_state = 0;
};

struct PeerRxEvent {
  PeerRxEventType type = PeerRxEventType::kNone;
  core::PeerStatusData heartbeat;
  PeerChallengeNonceAck nonce_ack;
  PeerCommandDecisionAck cmd_ack;
};

// COBS + CRC-16 Peer UART2 link (Main TX=5, RX=6 @ 230400 baud).
class PeerUartLink {
 public:
  explicit PeerUartLink(HardwareSerial &serial);

  void begin(int rx_pin, int tx_pin, uint32_t baud);
  bool sendHeartbeat(const core::PeerStatusData &msg);
  bool sendChallengeRelay(uint32_t session_id,
                          const uint8_t main_nonce[8],
                          const uint8_t *raw_req,
                          size_t req_len);
  bool sendSignedCmdRelay(const uint8_t *raw_cmd, size_t cmd_len);
  bool sendCommandCommit(uint32_t session_id, uint8_t cmd_code);
  PeerRxEvent poll(uint32_t now_ms);

 private:
  bool sendFramed(const uint8_t *payload, size_t len);
  static uint16_t crc16CcittFalse(const uint8_t *data, size_t len);
  bool decodeFrame(const uint8_t *raw, size_t len, uint32_t now_ms, PeerRxEvent *out);

  HardwareSerial &serial_;
  uint8_t rx_cobs_[96] = {0};
  size_t rx_pos_ = 0;
};

}  // namespace comms
}  // namespace rocket
