#pragma once

#include <stddef.h>
#include <stdint.h>

#include "CommandV3Generated.h"

namespace rocket {
namespace protocol {

struct ChallengeReqV3 {
  uint8_t source_id = 0;
  uint8_t target_fc = 0;
  uint8_t cmd_code = 0;
  uint32_t client_seq = 0;
};

struct ChallengeRespV3 {
  uint8_t source_id = 0;
  uint8_t status = 0;
  uint8_t cmd_code = 0;
  uint32_t session_id = 0;
  uint8_t main_nonce[8] = {0};
  uint8_t backup_nonce[8] = {0};
  uint32_t session_counter = 0;
  uint16_t ttl_ms = 0;
};

struct SignedCmdV3 {
  uint8_t source_id = 0;
  uint8_t transport = 0;
  uint8_t cmd_code = 0;
  uint32_t session_id = 0;
  uint32_t session_counter = 0;
  uint32_t param0 = 0;
  uint32_t param1 = 0;
  uint8_t mac64[8] = {0};
};

struct DualAckV3 {
  uint8_t source_id = 0;
  uint8_t cmd_code = 0;
  uint8_t overall_status = 0;
  uint32_t session_id = 0;
  uint8_t main_status = 0;
  uint8_t backup_status = 0;
  uint16_t main_reject_bits = 0;
  uint16_t backup_reject_bits = 0;
  uint8_t main_state = 0;
  uint8_t backup_state = 0;
};

// Canonical 34-byte message HMAC-SHA256 truncated to 8 bytes:
//   session_id(4) | main_nonce(8) | backup_nonce(8) | session_counter(4) |
//   source_id(1)  | cmd_code(1)   | param0(4)       | param1(4)  [little-endian]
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
                         uint8_t out_mac64[8]);

bool encodeChallengeReqV3(const ChallengeReqV3 &msg, uint8_t *out, size_t out_len);
bool decodeChallengeReqV3(const uint8_t *frame, size_t len, ChallengeReqV3 *out);

bool encodeChallengeRespV3(const ChallengeRespV3 &msg, uint8_t *out, size_t out_len);
bool decodeChallengeRespV3(const uint8_t *frame, size_t len, ChallengeRespV3 *out);

bool encodeSignedCmdV3(const SignedCmdV3 &msg, uint8_t *out, size_t out_len);
bool decodeSignedCmdV3(const uint8_t *frame, size_t len, SignedCmdV3 *out);

bool encodeDualAckV3(const DualAckV3 &msg, uint8_t *out, size_t out_len);
bool decodeDualAckV3(const uint8_t *frame, size_t len, DualAckV3 *out);

}  // namespace protocol
}  // namespace rocket
