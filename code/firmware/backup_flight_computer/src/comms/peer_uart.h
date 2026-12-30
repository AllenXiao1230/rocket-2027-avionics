#pragma once

#include <CommandV3.h>
#include <HardwareSerial.h>
#include <stddef.h>
#include <stdint.h>

#include "model/sensor_samples.h"

namespace rocket {
namespace comms {

enum class BackupPeerRxType : uint8_t {
  kNone = 0,
  kHeartbeat = 1,
  kChallengeRelay = 2,
  kSignedCmdRelay = 3,
  kCommandCommit = 4,
};

struct BackupPeerRxEvent {
  BackupPeerRxType type = BackupPeerRxType::kNone;
  core::PeerStatusData heartbeat;
  uint32_t session_id = 0;
  uint8_t cmd_code = 0;
  uint8_t main_nonce[8] = {0};
  protocol::ChallengeReqV3 challenge_req;
  protocol::SignedCmdV3 signed_cmd;
};

// Crossed COBS + CRC-16 Peer UART2 link (Backup RX=13, TX=14 @ 230400 baud).
class BackupPeerUartLink {
 public:
  explicit BackupPeerUartLink(HardwareSerial &serial);

  void begin(int rx_pin, int tx_pin, uint32_t baud);
  bool sendHeartbeat(const core::PeerStatusData &msg);
  bool sendChallengeNonceAck(uint32_t session_id, const uint8_t backup_nonce[8]);
  bool sendCommandDecisionAck(uint32_t session_id,
                              uint8_t status,
                              uint16_t reject_bits,
                              uint8_t backup_state);
  BackupPeerRxEvent poll(uint32_t now_ms);

 private:
  bool sendFramed(const uint8_t *payload, size_t len);
  static uint16_t crc16CcittFalse(const uint8_t *data, size_t len);
  bool decodeFrame(const uint8_t *raw, size_t len, uint32_t now_ms, BackupPeerRxEvent *out);

  HardwareSerial &serial_;
  uint8_t rx_cobs_[96] = {0};
  size_t rx_pos_ = 0;
};

}  // namespace comms
}  // namespace rocket
