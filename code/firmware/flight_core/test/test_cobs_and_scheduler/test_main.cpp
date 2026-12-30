#include <string.h>
#include <unity.h>

#include "peer/cobs_frame.h"
#include "telemetry/telemetry_v3_builder.h"

using namespace rocket::core;

void setUp() {}
void tearDown() {}

void testCobsRoundtripWithEmbeddedZeros() {
  const uint8_t src[] = {0x00, 0x11, 0x00, 0x00, 0x22, 0x33, 0x00};
  uint8_t enc[32];
  uint8_t dec[32];
  const size_t enc_len = cobsEncode(src, sizeof(src), enc, sizeof(enc));
  TEST_ASSERT_GREATER_THAN(0, enc_len);
  for (size_t i = 0; i < enc_len; ++i) {
    TEST_ASSERT_NOT_EQUAL(0, enc[i]);
  }
  const size_t dec_len = cobsDecode(enc, enc_len, dec, sizeof(dec));
  TEST_ASSERT_EQUAL_UINT32(sizeof(src), dec_len);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(src, dec, sizeof(src));
}

void testCobsEmptyPayload() {
  uint8_t enc[8];
  const size_t n = cobsEncode(nullptr, 0, enc, sizeof(enc));
  TEST_ASSERT_EQUAL_UINT32(1, n);
  TEST_ASSERT_EQUAL_UINT8(1, enc[0]);
}

void testCobsRejectsZeroDelimiterInInput() {
  const uint8_t bad[] = {0x02, 0x00, 0x01};
  uint8_t dec[8];
  TEST_ASSERT_EQUAL_UINT32(0, cobsDecode(bad, sizeof(bad), dec, sizeof(dec)));
}

void testPeerHeartbeatRoundtrip() {
  PeerStatusData msg;
  msg.fc_id = FcId::kBackup;
  msg.boot_session_id = 5;
  msg.sequence = 12345;
  msg.mission_cfg_rev = 12;
  msg.manifest_hash32 = 0xDEADBEEFu;
  msg.gnss_expected_cfg_id = 3;
  msg.gnss_qual_flags = 0x0A;
  msg.authority_state = AuthorityState::kBackupCo2Standby;
  msg.flight_state = FlightState::kAscent;
  msg.drogue_ch_state = ChannelState::kAvailable;
  msg.inhibit_bits = 0x0001;
  msg.fault_flags = 0x0010;
  msg.alt_valid = true;
  msg.alt_agl_m = 2843.65f;
  msg.vel_z_valid = true;
  msg.vel_z_mps = -12.34f;
  msg.recovery_capable = true;
  msg.dual_accept = true;

  uint8_t raw[kPeerHeartbeatLen];
  TEST_ASSERT_TRUE(encodePeerHeartbeat(msg, raw));
  uint8_t cobs[64];
  const size_t clen = cobsEncode(raw, sizeof(raw), cobs, sizeof(cobs));
  TEST_ASSERT_GREATER_THAN(0, clen);
  uint8_t un_cobs[64];
  const size_t ulen = cobsDecode(cobs, clen, un_cobs, sizeof(un_cobs));
  TEST_ASSERT_EQUAL_UINT32(kPeerHeartbeatLen, ulen);

  PeerStatusData dec;
  TEST_ASSERT_TRUE(decodePeerHeartbeat(un_cobs, ulen, 9999, &dec));
  TEST_ASSERT_EQUAL_UINT32(9999, dec.rx_timestamp_ms);
  TEST_ASSERT_EQUAL_UINT32(0xDEADBEEFu, dec.manifest_hash32);
  TEST_ASSERT_EQUAL_UINT32(12345, dec.sequence);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 2843.65f, dec.alt_agl_m);
  TEST_ASSERT_FLOAT_WITHIN(0.02f, -12.34f, dec.vel_z_mps);
  TEST_ASSERT_TRUE(dec.recovery_capable);
  TEST_ASSERT_TRUE(dec.dual_accept);
}

void testPeerHeartbeatCorruptCrcRejected() {
  PeerStatusData msg;
  uint8_t raw[kPeerHeartbeatLen];
  TEST_ASSERT_TRUE(encodePeerHeartbeat(msg, raw));
  raw[10] ^= 0x01;
  PeerStatusData dec;
  TEST_ASSERT_FALSE(decodePeerHeartbeat(raw, sizeof(raw), 100, &dec));
}

void testLoRaScheduler5HzCadence() {
  LoRaScheduler sch;
  const auto a0 = sch.poll(1000, FlightState::kSafe);
  TEST_ASSERT_TRUE(a0.tx_due);
  TEST_ASSERT_FALSE(a0.rx_window_allowed);
  const auto a1 = sch.poll(1050, FlightState::kSafe);
  TEST_ASSERT_FALSE(a1.tx_due);
  TEST_ASSERT_FALSE(a1.rx_window_allowed);  // inside 82 ms TX guard
  const auto a2 = sch.poll(1100, FlightState::kSafe);
  TEST_ASSERT_FALSE(a2.tx_due);
  TEST_ASSERT_TRUE(a2.rx_window_allowed);
  TEST_ASSERT_EQUAL_UINT32(100, a2.rx_window_ms);
  const auto a3 = sch.poll(1200, FlightState::kSafe);
  TEST_ASSERT_TRUE(a3.tx_due);
}

void testLoRaSchedulerHardDisablesRxPostLaunch() {
  LoRaScheduler sch;
  sch.poll(1000, FlightState::kAscent);
  const auto a = sch.poll(1120, FlightState::kAscent);
  TEST_ASSERT_FALSE(a.tx_due);
  TEST_ASSERT_FALSE(a.rx_window_allowed);
  TEST_ASSERT_EQUAL_UINT32(0, a.rx_window_ms);
}

void testLoRaSchedulerWrapSafe() {
  LoRaScheduler sch;
  TEST_ASSERT_TRUE(sch.poll(0xFFFFFF9Cu, FlightState::kReady).tx_due);  // 100 ms before wrap
  TEST_ASSERT_FALSE(sch.poll(50u, FlightState::kReady).tx_due);         // 150 ms elapsed
  TEST_ASSERT_TRUE(sch.poll(100u, FlightState::kReady).tx_due);         // 200 ms elapsed
}

void testLoRaSchedulerAllowsRxWhenArmedForDisarm() {
  LoRaScheduler sch;
  sch.poll(1000, FlightState::kArmed);
  const auto a = sch.poll(1120, FlightState::kArmed);
  TEST_ASSERT_FALSE(a.tx_due);
  TEST_ASSERT_TRUE(a.rx_window_allowed);
  TEST_ASSERT_EQUAL_UINT32(80, a.rx_window_ms);
}

void testPeerAgeEncodedWhenPresentButNotFresh() {
  TelemetryV3Builder builder;
  TelemetryV3Sample s;
  s.peer.present = true;
  s.peer.fresh = false;
  s.peer.peer_stale = true;
  s.peer.age_ms = 240;
  rocket::protocol::TelemetryV3Fields f;
  TEST_ASSERT_TRUE(builder.build(s, &f));
  TEST_ASSERT_EQUAL_UINT8(12, f.peer_age_20ms);
}

void testPeerHeartbeatVelZClampedAboveMach1() {
  PeerStatusData msg;
  msg.vel_z_valid = true;
  msg.vel_z_mps = 450.0f;  // > 327.67 m/s int16_t max
  uint8_t raw[kPeerHeartbeatLen];
  TEST_ASSERT_TRUE(encodePeerHeartbeat(msg, raw));
  PeerStatusData dec;
  TEST_ASSERT_TRUE(decodePeerHeartbeat(raw, sizeof(raw), 100, &dec));
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 327.67f, dec.vel_z_mps);

  msg.vel_z_mps = -450.0f;
  TEST_ASSERT_TRUE(encodePeerHeartbeat(msg, raw));
  TEST_ASSERT_TRUE(decodePeerHeartbeat(raw, sizeof(raw), 100, &dec));
  TEST_ASSERT_FLOAT_WITHIN(0.02f, -327.67f, dec.vel_z_mps);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testCobsRoundtripWithEmbeddedZeros);
  RUN_TEST(testCobsEmptyPayload);
  RUN_TEST(testCobsRejectsZeroDelimiterInInput);
  RUN_TEST(testPeerHeartbeatRoundtrip);
  RUN_TEST(testPeerHeartbeatCorruptCrcRejected);
  RUN_TEST(testLoRaScheduler5HzCadence);
  RUN_TEST(testLoRaSchedulerHardDisablesRxPostLaunch);
  RUN_TEST(testLoRaSchedulerWrapSafe);
  RUN_TEST(testLoRaSchedulerAllowsRxWhenArmedForDisarm);
  RUN_TEST(testPeerAgeEncodedWhenPresentButNotFresh);
  RUN_TEST(testPeerHeartbeatVelZClampedAboveMach1);
  return UNITY_END();
}
