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

PeerUartLink::PeerUartLink(HardwareSerial &serial) : serial_(serial) {}

void PeerUartLink::begin(int rx_pin, int tx_pin, uint32_t baud) {
  serial_.setRxBufferSize(512);
  serial_.begin(baud, SERIAL_8N1, rx_pin, tx_pin);
  rx_pos_ = 0;
}

uint16_t PeerUartLink::crc16CcittFalse(const uint8_t *data, size_t len) {
  uint16_t crc = 0xFFFFU;
  for (size_t i = 0; i < len; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int b = 0; b < 8; ++b) {
      if ((crc & 0x8000U) != 0U) {
        crc = static_cast<uint16_t>((crc << 1) ^ 0x1021U);
      } else {
        crc = static_cast<uint16_t>(crc << 1);
      }
    }
  }
  return crc;
}

bool PeerUartLink::sendFramed(const uint8_t *payload, size_t len) {
  uint8_t encoded[96];
  const size_t enc_len = core::cobsEncode(payload, len, encoded, sizeof(encoded) - 1);
  if (enc_len == 0) {
    return false;
  }
  encoded[enc_len] = 0x00;  // COBS packet delimiter
  return serial_.write(encoded, enc_len + 1) == (enc_len + 1);
}

bool PeerUartLink::sendHeartbeat(const core::PeerStatusData &msg) {
  uint8_t raw[core::kPeerHeartbeatLen];
  if (!core::encodePeerHeartbeat(msg, raw)) {
    return false;
  }
  return sendFramed(raw, sizeof(raw));
}

bool PeerUartLink::sendChallengeRelay(uint32_t session_id,
                                      const uint8_t main_nonce[8],
                                      const uint8_t *raw_req,
                                      size_t req_len) {
  if (main_nonce == nullptr || raw_req == nullptr || req_len > 32) {
    return false;
  }
  uint8_t pkt[56];
  pkt[0] = core::kPeerMsgCmdRelay;
  pkt[1] = kSubChallengeRelay;
  writeLeU32(pkt + 2, session_id);
  memcpy(pkt + 6, main_nonce, 8);
  memcpy(pkt + 14, raw_req, req_len);
  const size_t body_len = 14 + req_len;
  writeLeU16(pkt + body_len, crc16CcittFalse(pkt, body_len));
  return sendFramed(pkt, body_len + 2);
}

bool PeerUartLink::sendSignedCmdRelay(const uint8_t *raw_cmd, size_t cmd_len) {
  if (raw_cmd == nullptr || cmd_len > 48) {
    return false;
  }
  uint8_t pkt[64];
  pkt[0] = core::kPeerMsgCmdRelay;
  pkt[1] = kSubSignedCmdRelay;
  memcpy(pkt + 2, raw_cmd, cmd_len);
  const size_t body_len = 2 + cmd_len;
  writeLeU16(pkt + body_len, crc16CcittFalse(pkt, body_len));
  return sendFramed(pkt, body_len + 2);
}

bool PeerUartLink::sendCommandCommit(uint32_t session_id, uint8_t cmd_code) {
  uint8_t pkt[9];
  pkt[0] = core::kPeerMsgCmdRelay;
  pkt[1] = kSubCmdCommit;
  writeLeU32(pkt + 2, session_id);
  pkt[6] = cmd_code;
  writeLeU16(pkt + 7, crc16CcittFalse(pkt, 7));
  return sendFramed(pkt, sizeof(pkt));
}

bool PeerUartLink::decodeFrame(const uint8_t *raw,
                               size_t len,
                               uint32_t now_ms,
                               PeerRxEvent *out) {
  if (len == 0) {
    return false;
  }
  if (raw[0] == core::kPeerMsgHeartbeat && len == core::kPeerHeartbeatLen) {
    if (core::decodePeerHeartbeat(raw, len, now_ms, &out->heartbeat)) {
      out->type = PeerRxEventType::kHeartbeat;
      return true;
    }
    return false;
  }
  if (raw[0] == core::kPeerMsgCmdAck && len >= 4) {
    const uint16_t expected = crc16CcittFalse(raw, len - 2);
    const uint16_t actual = readLeU16(raw + len - 2);
    if (expected != actual) {
      return false;
    }
    if (raw[1] == kAckChallengeNonce && len == 16) {
      out->type = PeerRxEventType::kChallengeNonceAck;
      out->nonce_ack.session_id = readLeU32(raw + 2);
      memcpy(out->nonce_ack.backup_nonce, raw + 6, 8);
      return true;
    }
    if (raw[1] == kAckCommandDecision && len == 12) {
      out->type = PeerRxEventType::kCommandDecisionAck;
      out->cmd_ack.session_id = readLeU32(raw + 2);
      out->cmd_ack.status = raw[6];
      out->cmd_ack.reject_bits = readLeU16(raw + 7);
      out->cmd_ack.backup_state = raw[9];
      return true;
    }
  }
  return false;
}

PeerRxEvent PeerUartLink::poll(uint32_t now_ms) {
  PeerRxEvent ev;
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
      rx_pos_ = 0;  // Overflow -> drop frame and resync at next 0x00
    }
  }
  return ev;
}

}  // namespace comms
}  // namespace rocket
