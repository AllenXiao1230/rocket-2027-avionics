#include "CommandV3.h"

#include <string.h>

#include "CryptoSha256.h"
#include "TelemetryProtocol.h"

namespace rocket {
namespace protocol {
namespace {

void writeU16(uint8_t *out, size_t off, uint16_t v) {
  out[off] = static_cast<uint8_t>(v & 0xFFu);
  out[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
}

void writeU32(uint8_t *out, size_t off, uint32_t v) {
  out[off] = static_cast<uint8_t>(v & 0xFFu);
  out[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
  out[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
  out[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

uint16_t readU16(const uint8_t *in, size_t off) {
  return static_cast<uint16_t>(in[off]) |
         (static_cast<uint16_t>(in[off + 1]) << 8);
}

uint32_t readU32(const uint8_t *in, size_t off) {
  return static_cast<uint32_t>(in[off]) |
         (static_cast<uint32_t>(in[off + 1]) << 8) |
         (static_cast<uint32_t>(in[off + 2]) << 16) |
         (static_cast<uint32_t>(in[off + 3]) << 24);
}

void writeHeader(uint8_t *out, uint8_t total_len, uint8_t msg_type) {
  out[0] = kCommandV3Sync0;
  out[1] = kCommandV3Sync1;
  out[2] = kCommandV3Version;
  out[3] = total_len;
  out[4] = msg_type;
}

bool checkHeaderAndCrc(const uint8_t *frame,
                       size_t len,
                       uint8_t expected_len,
                       uint8_t expected_msg_type,
                       uint8_t crc_covered_len) {
  if (frame == nullptr ||
      len != expected_len ||
      frame[0] != kCommandV3Sync0 ||
      frame[1] != kCommandV3Sync1 ||
      frame[2] != kCommandV3Version ||
      frame[3] != expected_len ||
      frame[4] != expected_msg_type) {
    return false;
  }
  return crc16CcittFalse(frame, crc_covered_len) == readU16(frame, crc_covered_len);
}

}  // namespace

void computeCommandMac64(const uint8_t *key,
                         size_t key_length,
                         uint32_t session_id,
                         const uint8_t main_nonce[8],
                         const uint8_t backup_nonce[8],
                         uint32_t session_counter,
                         uint8_t source_id,
                         uint8_t cmd_code,
                         uint32_t param0,
                         uint32_t param1,
                         uint8_t out_mac64[8]) {
  uint8_t canonical[34];
  memset(canonical, 0, sizeof(canonical));
  writeU32(canonical, 0, session_id);
  if (main_nonce != nullptr) {
    memcpy(canonical + 4, main_nonce, 8);
  }
  if (backup_nonce != nullptr) {
    memcpy(canonical + 12, backup_nonce, 8);
  }
  writeU32(canonical, 20, session_counter);
  canonical[24] = source_id;
  canonical[25] = cmd_code;
  writeU32(canonical, 26, param0);
  writeU32(canonical, 30, param1);

  uint8_t full_mac[32];
  hmacSha256(key, key_length, canonical, sizeof(canonical), full_mac);
  memcpy(out_mac64, full_mac, 8);
}

bool encodeChallengeReqV3(const ChallengeReqV3 &msg, uint8_t *out, size_t out_len) {
  if (out == nullptr || out_len < kCmdV3LenChallengeReq) {
    return false;
  }
  memset(out, 0, kCmdV3LenChallengeReq);
  writeHeader(out, kCmdV3LenChallengeReq, kCmdV3MsgChallengeReq);
  out[kCmdV3ChallengeReqSourceId] = msg.source_id;
  out[kCmdV3ChallengeReqTargetFc] = msg.target_fc;
  out[kCmdV3ChallengeReqCmdCode] = msg.cmd_code;
  writeU32(out, kCmdV3ChallengeReqClientSeq, msg.client_seq);
  writeU16(out, kCmdV3ChallengeReqCrc16, crc16CcittFalse(out, kCmdV3CrcLenChallengeReq));
  return true;
}

bool decodeChallengeReqV3(const uint8_t *frame, size_t len, ChallengeReqV3 *out) {
  if (out == nullptr || !checkHeaderAndCrc(frame, len, kCmdV3LenChallengeReq,
                                           kCmdV3MsgChallengeReq, kCmdV3CrcLenChallengeReq)) {
    return false;
  }
  out->source_id = frame[kCmdV3ChallengeReqSourceId];
  out->target_fc = frame[kCmdV3ChallengeReqTargetFc];
  out->cmd_code = frame[kCmdV3ChallengeReqCmdCode];
  out->client_seq = readU32(frame, kCmdV3ChallengeReqClientSeq);
  return true;
}

bool encodeChallengeRespV3(const ChallengeRespV3 &msg, uint8_t *out, size_t out_len) {
  if (out == nullptr || out_len < kCmdV3LenChallengeResp) {
    return false;
  }
  memset(out, 0, kCmdV3LenChallengeResp);
  writeHeader(out, kCmdV3LenChallengeResp, kCmdV3MsgChallengeResp);
  out[kCmdV3ChallengeRespSourceId] = msg.source_id;
  out[kCmdV3ChallengeRespStatus] = msg.status;
  out[kCmdV3ChallengeRespCmdCode] = msg.cmd_code;
  writeU32(out, kCmdV3ChallengeRespSessionId, msg.session_id);
  memcpy(out + kCmdV3ChallengeRespMainNonce, msg.main_nonce, 8);
  memcpy(out + kCmdV3ChallengeRespBackupNonce, msg.backup_nonce, 8);
  writeU32(out, kCmdV3ChallengeRespSessionCounter, msg.session_counter);
  writeU16(out, kCmdV3ChallengeRespTtlMs, msg.ttl_ms);
  writeU16(out, kCmdV3ChallengeRespCrc16, crc16CcittFalse(out, kCmdV3CrcLenChallengeResp));
  return true;
}

bool decodeChallengeRespV3(const uint8_t *frame, size_t len, ChallengeRespV3 *out) {
  if (out == nullptr || !checkHeaderAndCrc(frame, len, kCmdV3LenChallengeResp,
                                           kCmdV3MsgChallengeResp, kCmdV3CrcLenChallengeResp)) {
    return false;
  }
  out->source_id = frame[kCmdV3ChallengeRespSourceId];
  out->status = frame[kCmdV3ChallengeRespStatus];
  out->cmd_code = frame[kCmdV3ChallengeRespCmdCode];
  out->session_id = readU32(frame, kCmdV3ChallengeRespSessionId);
  memcpy(out->main_nonce, frame + kCmdV3ChallengeRespMainNonce, 8);
  memcpy(out->backup_nonce, frame + kCmdV3ChallengeRespBackupNonce, 8);
  out->session_counter = readU32(frame, kCmdV3ChallengeRespSessionCounter);
  out->ttl_ms = readU16(frame, kCmdV3ChallengeRespTtlMs);
  return true;
}

bool encodeSignedCmdV3(const SignedCmdV3 &msg, uint8_t *out, size_t out_len) {
  if (out == nullptr || out_len < kCmdV3LenSignedCmd) {
    return false;
  }
  memset(out, 0, kCmdV3LenSignedCmd);
  writeHeader(out, kCmdV3LenSignedCmd, kCmdV3MsgSignedCmd);
  out[kCmdV3SignedCmdSourceId] = msg.source_id;
  out[kCmdV3SignedCmdTransport] = msg.transport;
  out[kCmdV3SignedCmdCmdCode] = msg.cmd_code;
  writeU32(out, kCmdV3SignedCmdSessionId, msg.session_id);
  writeU32(out, kCmdV3SignedCmdSessionCounter, msg.session_counter);
  writeU32(out, kCmdV3SignedCmdParam0, msg.param0);
  writeU32(out, kCmdV3SignedCmdParam1, msg.param1);
  memcpy(out + kCmdV3SignedCmdMac64, msg.mac64, 8);
  writeU16(out, kCmdV3SignedCmdCrc16, crc16CcittFalse(out, kCmdV3CrcLenSignedCmd));
  return true;
}

bool decodeSignedCmdV3(const uint8_t *frame, size_t len, SignedCmdV3 *out) {
  if (out == nullptr || !checkHeaderAndCrc(frame, len, kCmdV3LenSignedCmd,
                                           kCmdV3MsgSignedCmd, kCmdV3CrcLenSignedCmd)) {
    return false;
  }
  out->source_id = frame[kCmdV3SignedCmdSourceId];
  out->transport = frame[kCmdV3SignedCmdTransport];
  out->cmd_code = frame[kCmdV3SignedCmdCmdCode];
  out->session_id = readU32(frame, kCmdV3SignedCmdSessionId);
  out->session_counter = readU32(frame, kCmdV3SignedCmdSessionCounter);
  out->param0 = readU32(frame, kCmdV3SignedCmdParam0);
  out->param1 = readU32(frame, kCmdV3SignedCmdParam1);
  memcpy(out->mac64, frame + kCmdV3SignedCmdMac64, 8);
  return true;
}

bool encodeDualAckV3(const DualAckV3 &msg, uint8_t *out, size_t out_len) {
  if (out == nullptr || out_len < kCmdV3LenDualAck) {
    return false;
  }
  memset(out, 0, kCmdV3LenDualAck);
  writeHeader(out, kCmdV3LenDualAck, kCmdV3MsgDualAck);
  out[kCmdV3DualAckSourceId] = msg.source_id;
  out[kCmdV3DualAckCmdCode] = msg.cmd_code;
  out[kCmdV3DualAckOverallStatus] = msg.overall_status;
  writeU32(out, kCmdV3DualAckSessionId, msg.session_id);
  out[kCmdV3DualAckMainStatus] = msg.main_status;
  out[kCmdV3DualAckBackupStatus] = msg.backup_status;
  writeU16(out, kCmdV3DualAckMainRejectBits, msg.main_reject_bits);
  writeU16(out, kCmdV3DualAckBackupRejectBits, msg.backup_reject_bits);
  out[kCmdV3DualAckMainState] = msg.main_state;
  out[kCmdV3DualAckBackupState] = msg.backup_state;
  writeU16(out, kCmdV3DualAckCrc16, crc16CcittFalse(out, kCmdV3CrcLenDualAck));
  return true;
}

bool decodeDualAckV3(const uint8_t *frame, size_t len, DualAckV3 *out) {
  if (out == nullptr || !checkHeaderAndCrc(frame, len, kCmdV3LenDualAck,
                                           kCmdV3MsgDualAck, kCmdV3CrcLenDualAck)) {
    return false;
  }
  out->source_id = frame[kCmdV3DualAckSourceId];
  out->cmd_code = frame[kCmdV3DualAckCmdCode];
  out->overall_status = frame[kCmdV3DualAckOverallStatus];
  out->session_id = readU32(frame, kCmdV3DualAckSessionId);
  out->main_status = frame[kCmdV3DualAckMainStatus];
  out->backup_status = frame[kCmdV3DualAckBackupStatus];
  out->main_reject_bits = readU16(frame, kCmdV3DualAckMainRejectBits);
  out->backup_reject_bits = readU16(frame, kCmdV3DualAckBackupRejectBits);
  out->main_state = frame[kCmdV3DualAckMainState];
  out->backup_state = frame[kCmdV3DualAckBackupState];
  return true;
}

}  // namespace protocol
}  // namespace rocket
