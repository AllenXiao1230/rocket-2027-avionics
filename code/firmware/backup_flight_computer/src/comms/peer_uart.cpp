#include "comms/peer_uart.h"

#include <string.h>

#include "peer/cobs_frame.h"

namespace rocket {
namespace comms {

namespace {
constexpr uint8_t kSubChallengeRelay = 0x01;
constexpr uint8_t kSubSignedCmdRelay = 0x02;
constexpr uint8_t kSubCmdCommit = 0x03;
constexpr uint8_t kAckChallengeNonce = 0x01;
constexpr uint8_t kAckCommandDecision = 0x02;

void writeLeU16(uint8_t *p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
}

void writeLeU32(uint8_t *p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

uint16_t readLeU16(const uint8_t *p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t readLeU32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
}  // namespace

BackupPeerUartLink::BackupPeerUartLink(HardwareSerial &serial) : serial_(serial) {}

void BackupPeerUartLink::begin(int rx_pin, int tx_pin, uint32_t baud) {
  serial_.setRxBufferSize(512);
  serial_.begin(baud, SERIAL_8N1, rx_pin, tx_pin);
  rx_pos_ = 0;
}

uint16_t BackupPeerUartLink::crc16CcittFalse(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFFU;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 0x8000U) != 0U
                ? static_cast<uint16_t>((crc << 1) ^ 0x1021U)
                : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

bool BackupPeerUartLink::sendFramed(const uint8_t *payload, size_t len) {
  uint8_t encoded[96];
  const size_t enc_len = core::cobsEncode(payload, len, encoded, sizeof(encoded) - 1);
  if (enc_len == 0) {
    return false;
  }
  encoded[enc_len] = 0x00;
  return serial_.write(encoded, enc_len + 1) == (enc_len + 1);
}

bool BackupPeerUartLink::sendHeartbeat(const core::PeerStatusData &msg) {
  uint8_t raw[core::kPeerHeartbeatLen];
  if (!core::encodePeerHeartbeat(msg, raw)) {
    return false;
  }
  return sendFramed(raw, sizeof(raw));
}

bool BackupPeerUartLink::sendChallengeNonceAck(uint32_t session_id,
                                               const uint8_t backup_nonce[8]) {
  uint8_t pkt[16];
  pkt[0] = core::kPeerMsgCmdAck;
  pkt[1] = kAckChallengeNonce;
  writeLeU32(pkt + 2, session_id);
  memcpy(pkt + 6, backup_nonce, 8);
  writeLeU16(pkt + 14, crc16CcittFalse(pkt, 14));
  return sendFramed(pkt, sizeof(pkt));
}

bool BackupPeerUartLink::sendCommandDecisionAck(uint32_t session_id,
                                                uint8_t status,
                                                uint16_t reject_bits,
                                                uint8_t backup_state) {
  uint8_t pkt[12];
  pkt[0] = core::kPeerMsgCmdAck;
  pkt[1] = kAckCommandDecision;
  writeLeU32(pkt + 2, session_id);
  pkt[6] = status;
  writeLeU16(pkt + 7, reject_bits);
  pkt[9] = backup_state;
  writeLeU16(pkt + 10, crc16CcittFalse(pkt, 10));
  return sendFramed(pkt, sizeof(pkt));
}

bool BackupPeerUartLink::decodeFrame(const uint8_t *raw,
                                     size_t len,
                                     uint32_t now_ms,
                                     BackupPeerRxEvent *out) {
  if (len == 0) {
    return false;
  }
  if (raw[0] == core::kPeerMsgHeartbeat && len == core::kPeerHeartbeatLen) {
    if (core::decodePeerHeartbeat(raw, len, now_ms, &out->heartbeat)) {
      out->type = BackupPeerRxType::kHeartbeat;
      return true;
    }
    return false;
  }
  if (raw[0] == core::kPeerMsgCmdRelay && len >= 4) {
    const uint16_t expected = crc16CcittFalse(raw, len - 2);
    const uint16_t actual = readLeU16(raw + len - 2);
    if (expected != actual) {
      return false;
    }
    if (raw[1] == kSubChallengeRelay && len == (16 + protocol::kCmdV3LenChallengeReq)) {
      out->session_id = readLeU32(raw + 2);
      memcpy(out->main_nonce, raw + 6, 8);
      if (protocol::decodeChallengeReqV3(raw + 14, protocol::kCmdV3LenChallengeReq,
                                         &out->challenge_req)) {
        out->type = BackupPeerRxType::kChallengeRelay;
        return true;
      }
    } else if (raw[1] == kSubSignedCmdRelay && len == (4 + protocol::kCmdV3LenSignedCmd)) {
      if (protocol::decodeSignedCmdV3(raw + 2, protocol::kCmdV3LenSignedCmd,
                                      &out->signed_cmd)) {
        out->session_id = out->signed_cmd.session_id;
        out->cmd_code = out->signed_cmd.cmd_code;
        out->type = BackupPeerRxType::kSignedCmdRelay;
        return true;
      }
    } else if (raw[1] == kSubCmdCommit && len == 9) {
      out->session_id = readLeU32(raw + 2);
      out->cmd_code = raw[6];
      out->type = BackupPeerRxType::kCommandCommit;
      return true;
    }
  }
  return false;
}

BackupPeerRxEvent BackupPeerUartLink::poll(uint32_t now_ms) {
  BackupPeerRxEvent ev;
  while (serial_.available() > 0) {
    const int ch = serial_.read();
    if (ch < 0) {
      break;
    }
    const uint8_t b = static_cast<uint8_t>(ch);
    if (b == 0x00) {
      if (rx_pos_ > 0) {
        uint8_t decoded[96];
        const size_t dec_len = core::cobsDecode(rx_cobs_, rx_pos_, decoded, sizeof(decoded));
        rx_pos_ = 0;
        if (dec_len > 0 && decodeFrame(decoded, dec_len, now_ms, &ev)) {
          return ev;
        }
      }
      continue;
    }
    if (rx_pos_ < sizeof(rx_cobs_)) {
      rx_cobs_[rx_pos_++] = b;
    } else {
      rx_pos_ = 0;
    }
  }
  return ev;
}

}  // namespace comms
}  // namespace rocket
