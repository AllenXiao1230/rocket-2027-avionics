#include <string.h>
#include <unity.h>

#include <CommandV3.h>
#include <CryptoSha256.h>

using namespace rocket::protocol;

namespace {

const uint8_t kExpectedSignedCmd[34] = {
    0xa5, 0x5a, 0x03, 0x22, 0x12, 0x01, 0x02, 0x01, 0x78, 0x56, 0x34, 0x12,
    0x2a, 0x00, 0x00, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xd7, 0xe5, 0x30, 0xd1, 0xc6, 0x0e, 0x8f, 0x58, 0x89, 0x90,
};

}  // namespace

void setUp() {}
void tearDown() {}

void testSha256AbcVector() {
  const uint8_t expected[32] = {
      0xba, 0x78, 0x16, 0xbf, 0x8f, 0x01, 0xcf, 0xea,
      0x41, 0x41, 0x40, 0xde, 0x5d, 0xae, 0x22, 0x23,
      0xb0, 0x03, 0x61, 0xa3, 0x96, 0x17, 0x7a, 0x9c,
      0xb4, 0x10, 0xff, 0x61, 0xf2, 0x00, 0x15, 0xad,
  };
  uint8_t digest[32];
  sha256(reinterpret_cast<const uint8_t *>("abc"), 3, digest);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, digest, 32);
}

void testHmacSha256Rfc4231Case2() {
  const uint8_t key[] = {'J', 'e', 'f', 'e'};
  const uint8_t data[] = "what do ya want for nothing?";
  const uint8_t expected[32] = {
      0x5b, 0xdc, 0xc1, 0x46, 0xbf, 0x60, 0x75, 0x4e,
      0x6a, 0x04, 0x24, 0x26, 0x08, 0x95, 0x75, 0xc7,
      0x5a, 0x00, 0x3f, 0x08, 0x9d, 0x27, 0x39, 0x83,
      0x9d, 0xec, 0x58, 0xb9, 0x64, 0xec, 0x38, 0x43,
  };
  uint8_t mac[32];
  hmacSha256(key, sizeof(key), data, strlen(reinterpret_cast<const char *>(data)), mac);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, mac, 32);
}

void testSignedCmdMatchesPythonGoldenVector() {
  const uint8_t key[] = "rocket-2027-golden-test-key-0001";
  const uint8_t mn[8] = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08};
  const uint8_t bn[8] = {0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18};
  SignedCmdV3 cmd;
  cmd.source_id = 1;
  cmd.transport = static_cast<uint8_t>(CmdV3Transport::kLoraPad);
  cmd.cmd_code = static_cast<uint8_t>(CmdV3CmdCode::kArmRequest);
  cmd.session_id = 0x12345678u;
  cmd.session_counter = 42u;
  cmd.param0 = 12u;
  cmd.param1 = 0u;
  computeCommandMac64(key, 32, cmd.session_id, mn, bn, cmd.session_counter,
                      cmd.source_id, cmd.cmd_code, cmd.param0, cmd.param1, cmd.mac64);
  uint8_t wire[kCmdV3LenSignedCmd];
  TEST_ASSERT_TRUE(encodeSignedCmdV3(cmd, wire, sizeof(wire)));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kExpectedSignedCmd, wire, sizeof(kExpectedSignedCmd));
}

void testChallengeReqRoundtrip() {
  ChallengeReqV3 req{2, 1, static_cast<uint8_t>(CmdV3CmdCode::kRtcSync), 555u};
  uint8_t buf[kCmdV3LenChallengeReq];
  TEST_ASSERT_TRUE(encodeChallengeReqV3(req, buf, sizeof(buf)));
  ChallengeReqV3 dec;
  TEST_ASSERT_TRUE(decodeChallengeReqV3(buf, sizeof(buf), &dec));
  TEST_ASSERT_EQUAL_UINT8(req.source_id, dec.source_id);
  TEST_ASSERT_EQUAL_UINT8(req.target_fc, dec.target_fc);
  TEST_ASSERT_EQUAL_UINT8(req.cmd_code, dec.cmd_code);
  TEST_ASSERT_EQUAL_UINT32(req.client_seq, dec.client_seq);
}

void testChallengeRespRoundtrip() {
  ChallengeRespV3 resp;
  resp.source_id = 1;
  resp.status = 0;
  resp.cmd_code = 1;
  resp.session_id = 0xAABBCCDDu;
  resp.main_nonce[0] = 0xDE;
  resp.backup_nonce[7] = 0xAD;
  resp.session_counter = 9;
  resp.ttl_ms = 8000;
  uint8_t buf[kCmdV3LenChallengeResp];
  TEST_ASSERT_TRUE(encodeChallengeRespV3(resp, buf, sizeof(buf)));
  ChallengeRespV3 dec;
  TEST_ASSERT_TRUE(decodeChallengeRespV3(buf, sizeof(buf), &dec));
  TEST_ASSERT_EQUAL_UINT32(resp.session_id, dec.session_id);
  TEST_ASSERT_EQUAL_UINT8(0xDE, dec.main_nonce[0]);
  TEST_ASSERT_EQUAL_UINT8(0xAD, dec.backup_nonce[7]);
  TEST_ASSERT_EQUAL_UINT16(8000, dec.ttl_ms);
}

void testDualAckRoundtrip() {
  DualAckV3 ack{1, 1, 0, 0x7777u, 0, 0, 0, 0, 3, 3};
  uint8_t buf[kCmdV3LenDualAck];
  TEST_ASSERT_TRUE(encodeDualAckV3(ack, buf, sizeof(buf)));
  DualAckV3 dec;
  TEST_ASSERT_TRUE(decodeDualAckV3(buf, sizeof(buf), &dec));
  TEST_ASSERT_EQUAL_UINT32(0x7777u, dec.session_id);
  TEST_ASSERT_EQUAL_UINT8(3, dec.main_state);
  TEST_ASSERT_EQUAL_UINT8(3, dec.backup_state);
}

void testCorruptedCrcRejected() {
  uint8_t buf[kCmdV3LenSignedCmd];
  memcpy(buf, kExpectedSignedCmd, sizeof(buf));
  buf[10] ^= 0x80;
  SignedCmdV3 dec;
  TEST_ASSERT_FALSE(decodeSignedCmdV3(buf, sizeof(buf), &dec));
}

void testConstantTimeEqual() {
  const uint8_t a[4] = {1, 2, 3, 4};
  const uint8_t b[4] = {1, 2, 3, 4};
  const uint8_t c[4] = {1, 2, 3, 5};
  TEST_ASSERT_TRUE(constantTimeEqual(a, b, 4));
  TEST_ASSERT_FALSE(constantTimeEqual(a, c, 4));
}

void testWrongLengthRejected() {
  SignedCmdV3 dec;
  TEST_ASSERT_FALSE(decodeSignedCmdV3(kExpectedSignedCmd, 20, &dec));
}

void testMacChangesOnParamTamper() {
  const uint8_t key[] = "rocket-2027-golden-test-key-0001";
  const uint8_t mn[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  const uint8_t bn[8] = {8, 7, 6, 5, 4, 3, 2, 1};
  uint8_t m1[8], m2[8];
  computeCommandMac64(key, 32, 1, mn, bn, 1, 1, 1, 10, 0, m1);
  computeCommandMac64(key, 32, 1, mn, bn, 1, 1, 1, 11, 0, m2);
  TEST_ASSERT_FALSE(constantTimeEqual(m1, m2, 8));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testSha256AbcVector);
  RUN_TEST(testHmacSha256Rfc4231Case2);
  RUN_TEST(testSignedCmdMatchesPythonGoldenVector);
  RUN_TEST(testChallengeReqRoundtrip);
  RUN_TEST(testChallengeRespRoundtrip);
  RUN_TEST(testDualAckRoundtrip);
  RUN_TEST(testCorruptedCrcRejected);
  RUN_TEST(testConstantTimeEqual);
  RUN_TEST(testWrongLengthRejected);
  RUN_TEST(testMacChangesOnParamTamper);
  return UNITY_END();
}
