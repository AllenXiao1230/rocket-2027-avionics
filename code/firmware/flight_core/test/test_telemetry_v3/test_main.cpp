#include <math.h>
#include <string.h>
#include <unity.h>

#include <TelemetryV3.h>
#include "storage/binary_v3_log.h"
#include "telemetry/telemetry_v3_builder.h"

using namespace rocket::protocol;
using namespace rocket::core;

namespace {

const uint8_t kExpectedV3GoldenHex[104] = {
    0xa5, 0x5a, 0x03, 0x68, 0x01, 0x47, 0x00, 0x04, 0x00, 0x00, 0x04, 0xa6, 0x00,
    0x00, 0xa0, 0xee, 0x32, 0x6b, 0x0c, 0x00, 0xcd, 0xab, 0x03, 0x0b, 0x14, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x05, 0x02, 0xff, 0xff, 0x05, 0x00, 0x94, 0x11, 0x88,
    0xff, 0x50, 0x00, 0x0f, 0x00, 0xe2, 0xff, 0x05, 0x00, 0xfa, 0x00, 0x92, 0xff,
    0x9a, 0x01, 0x04, 0xa6, 0x92, 0x09, 0x95, 0x29, 0x33, 0x0d, 0xd9, 0x89, 0x0e,
    0x48, 0x31, 0x4c, 0xb0, 0xb9, 0xb0, 0x04, 0xce, 0x01, 0x1a, 0x4c, 0x82, 0x46,
    0x00, 0x00, 0x45, 0x45, 0x00, 0x00, 0xb8, 0x1f, 0x4f, 0x24, 0x1a, 0x03, 0x00,
    0x32, 0x01, 0x00, 0x0c, 0x00, 0x00, 0x00, 0x17, 0x4c, 0x5a, 0x46, 0x52, 0x10,
};

}  // namespace

void setUp() {}
void tearDown() {}

void testGoldenFrameMatchesPythonVector() {
  TelemetryV3Fields f;
  f.fc_id = static_cast<uint8_t>(V3FcId::kMain);
  f.boot_session_id = 7;
  f.sequence = 1024;
  f.uptime_ms = 42500;
  f.utc_unix_s = 1798500000;
  f.mission_cfg_rev = 12;
  f.manifest_hash16 = 0xABCD;
  f.gnss_expected_cfg_id = 3;
  f.gnss_qual_flags = kV3GnssQualMainQualified | kV3GnssQualBackupQualified | kV3GnssQualLocked;
  f.authority_state = static_cast<uint8_t>(V3AuthorityState::kMainPrimary);
  f.flight_state = static_cast<uint8_t>(V3FlightState::kAscent);
  f.drogue_ch_state = static_cast<uint8_t>(V3ChannelState::kAvailable);
  f.main_ch_state = static_cast<uint8_t>(V3ChannelState::kInhibited);
  f.local_inhibit_bits = 0x0001;
  f.fault_flags = 0x0000;
  f.last_event_code = 5;
  f.last_event_seq = 2;
  f.valid_flags = 0xFFFF;

  const float q[4] = {0.9238795f, 0.0f, 0.3826834f, 0.0f};
  uint8_t dropped = 0;
  TEST_ASSERT_TRUE(encodeSmallestThreeQuat(q, f.q_nb_s3, &dropped));
  f.src_heading_quat_flags =
      static_cast<uint16_t>((1u << kV3SrcAltShift) |
                            (static_cast<uint16_t>(V3HeadingSource::kRelativeYaw) << kV3SrcHeadingShift) |
                            (static_cast<uint16_t>(V3BuildSafetyMode::kObserveOnly) << kV3SrcBuildModeShift) |
                            (static_cast<uint16_t>(dropped) << kV3SrcQuatDropShift));

  f.accel_raw_mg[0] = 4500;
  f.accel_raw_mg[1] = -120;
  f.accel_raw_mg[2] = 80;
  f.gyro_raw_ddeg_s[0] = 15;
  f.gyro_raw_ddeg_s[1] = -30;
  f.gyro_raw_ddeg_s[2] = 5;
  f.mag_raw_0p1uT[0] = 250;
  f.mag_raw_0p1uT[1] = -110;
  f.mag_raw_0p1uT[2] = 410;
  f.baro_press_2pa = encodePress2Pa(85000.0f, true);
  f.baro_temp_cdeg = 2450;
  f.gps_lat_e7 = 221456789;
  f.gps_lon_e7 = 1208912345;
  f.gps_alt_dm_off = encodeAltDmOffset(1450.5f, true);
  f.gps_vel_d_cms = -18000;
  f.gps_speed_cms = 1200;
  f.gps_sats_fix = (3u << 6) | 14u;
  f.bq_and_aux_sense = 0x01;
  f.alt_agl_dm_off = encodeAltDmOffset(1448.2f, true);
  f.vel_z_cms = 18050;
  f.battery_mv = 8120;

  f.peer_flags = kV3PeerPresent | kV3PeerFresh | kV3PeerCfgMatch | kV3PeerGnssMatch;
  f.peer_fc_id = static_cast<uint8_t>(V3FcId::kBackup);
  f.peer_authority_state = static_cast<uint8_t>(V3AuthorityState::kBackupCo2Standby);
  f.peer_flight_state = static_cast<uint8_t>(V3FlightState::kAscent);
  f.peer_drogue_ch_state = static_cast<uint8_t>(V3ChannelState::kAvailable);
  f.peer_gnss_qual_flags = kV3GnssQualBackupQualified | kV3GnssQualLocked;
  f.peer_age_20ms = encodePeerAge20ms(60, true);
  f.peer_boot_id = 3;
  f.peer_seq_low12 = 512;
  f.peer_inhibit_bits = 0x0001;
  f.peer_cfg_rev = 12;
  f.peer_fault_flags = 0x0000;
  f.peer_alt_agl_dm_off = encodeAltDmOffset(1447.9f, true);
  f.peer_vel_z_cms = 18010;

  uint8_t wire[kTelemetryV3FrameLength];
  TEST_ASSERT_TRUE(encodeTelemetryV3(f, wire, sizeof(wire)));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(kExpectedV3GoldenHex, wire, kTelemetryV3FrameLength);
}

void testDecodeGoldenFrame() {
  TelemetryV3Fields out;
  TEST_ASSERT_TRUE(decodeTelemetryV3(kExpectedV3GoldenHex, sizeof(kExpectedV3GoldenHex), &out));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(V3FcId::kMain), out.fc_id);
  TEST_ASSERT_EQUAL_UINT8(7, out.boot_session_id);
  TEST_ASSERT_EQUAL_UINT32(1024, out.sequence);
  TEST_ASSERT_EQUAL_UINT16(12, out.mission_cfg_rev);
  TEST_ASSERT_EQUAL_UINT16(12, out.peer_cfg_rev);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(V3FcId::kBackup), out.peer_fc_id);
  float alt = 0.0f;
  TEST_ASSERT_TRUE(decodeAltDmOffset(out.alt_agl_dm_off, &alt));
  TEST_ASSERT_FLOAT_WITHIN(0.11f, 1448.2f, alt);
}

void testSingleBitFlipRejected() {
  uint8_t bad[kTelemetryV3FrameLength];
  memcpy(bad, kExpectedV3GoldenHex, sizeof(bad));
  bad[77] ^= 0x04;
  TEST_ASSERT_FALSE(isValidTelemetryV3(bad, sizeof(bad)));
  TelemetryV3Fields out;
  TEST_ASSERT_FALSE(decodeTelemetryV3(bad, sizeof(bad), &out));
}

void testSmallestThreeAllAxesAndSignFlip() {
  const float samples[4][4] = {
      {0.96f, 0.10f, -0.20f, 0.15f},
      {0.10f, -0.96f, 0.20f, 0.15f},
      {0.15f, 0.20f, 0.94f, -0.10f},
      {-0.10f, 0.20f, 0.15f, -0.95f},
  };
  for (int k = 0; k < 4; ++k) {
    float n = sqrtf(samples[k][0] * samples[k][0] + samples[k][1] * samples[k][1] +
                    samples[k][2] * samples[k][2] + samples[k][3] * samples[k][3]);
    float qn[4] = {samples[k][0] / n, samples[k][1] / n, samples[k][2] / n, samples[k][3] / n};
    int16_t s3[3];
    uint8_t drop = 0;
    TEST_ASSERT_TRUE(encodeSmallestThreeQuat(qn, s3, &drop));
    float rec[4];
    decodeSmallestThreeQuat(s3, drop, rec);
    float dot = fabsf(qn[0] * rec[0] + qn[1] * rec[1] + qn[2] * rec[2] + qn[3] * rec[3]);
    if (dot > 1.0f) dot = 1.0f;
    const float err_deg = 2.0f * acosf(dot) * 57.2957795f;
    TEST_ASSERT_LESS_THAN_FLOAT(0.01f, err_deg);
  }
}

void testAltitudeOffsetBoundsAndSentinel() {
  TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, encodeAltDmOffset(0.0f, false));
  float out = 0.0f;
  TEST_ASSERT_FALSE(decodeAltDmOffset(UINT16_MAX, &out));
  TEST_ASSERT_EQUAL_UINT16(0, encodeAltDmOffset(-999.0f, true));
  TEST_ASSERT_EQUAL_UINT16(kV3AltMaxRaw, encodeAltDmOffset(9000.0f, true));
  TEST_ASSERT_TRUE(decodeAltDmOffset(encodeAltDmOffset(2843.6f, true), &out));
  TEST_ASSERT_FLOAT_WITHIN(0.06f, 2843.6f, out);
}

void testPressure2PaAndPeerAge() {
  float p = 0.0f;
  TEST_ASSERT_FALSE(decodePress2Pa(encodePress2Pa(101325.0f, false), &p));
  TEST_ASSERT_TRUE(decodePress2Pa(encodePress2Pa(101325.0f, true), &p));
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 101325.0f, p);
  uint32_t age = 0;
  TEST_ASSERT_TRUE(decodePeerAge20ms(encodePeerAge20ms(80, true), &age));
  TEST_ASSERT_EQUAL_UINT32(80, age);
  TEST_ASSERT_FALSE(decodePeerAge20ms(encodePeerAge20ms(80, false), &age));
}

void testInvalidFlagsZeroOutPeerAndSensors() {
  TelemetryV3Fields f;
  f.valid_flags = 0;
  f.battery_mv = 8000;
  f.peer_cfg_rev = 42;
  uint8_t wire[kTelemetryV3FrameLength];
  TEST_ASSERT_TRUE(encodeTelemetryV3(f, wire, sizeof(wire)));
  TelemetryV3Fields d;
  TEST_ASSERT_TRUE(decodeTelemetryV3(wire, sizeof(wire), &d));
  TEST_ASSERT_EQUAL_UINT16(UINT16_MAX, d.battery_mv);
  TEST_ASSERT_EQUAL_INT16(INT16_MIN, d.accel_raw_mg[0]);
  TEST_ASSERT_EQUAL_UINT16(0, d.peer_cfg_rev);
  TEST_ASSERT_EQUAL_UINT8(kV3PeerAgeStaleRaw, d.peer_age_20ms);
}

void testBuilderSequenceOnlyIncrementsOnSuccess() {
  TelemetryV3Builder b;
  TelemetryV3Sample s;
  s.fc_id = FcId::kMain;
  uint8_t tiny[10];
  TEST_ASSERT_FALSE(b.encodeNext(s, tiny, sizeof(tiny)));
  TEST_ASSERT_EQUAL_UINT32(0, b.sequence());
  uint8_t full[kTelemetryV3FrameLength];
  TEST_ASSERT_TRUE(b.encodeNext(s, full, sizeof(full)));
  TEST_ASSERT_EQUAL_UINT32(1, b.sequence());
}

void testBinaryV3LogExtractsValidRecordsPastNoise() {
  uint8_t stream[4 + kTelemetryV3FrameLength + 3 + kTelemetryV3FrameLength + 10];
  memset(stream, 0xCC, sizeof(stream));
  memcpy(stream + 4, kExpectedV3GoldenHex, kTelemetryV3FrameLength);
  memcpy(stream + 4 + kTelemetryV3FrameLength + 3, kExpectedV3GoldenHex, kTelemetryV3FrameLength);
  size_t offsets[4];
  const size_t n = BinaryV3Log::extractValidRecords(stream, sizeof(stream), offsets, 4);
  TEST_ASSERT_EQUAL_UINT32(2, n);
  TEST_ASSERT_EQUAL_UINT32(4, offsets[0]);
  TEST_ASSERT_EQUAL_UINT32(4 + kTelemetryV3FrameLength + 3, offsets[1]);
}

void testZeroLengthQuatRejected() {
  const float qz[4] = {0.0f, 0.0f, 0.0f, 0.0f};
  int16_t s3[3];
  uint8_t drop = 0;
  TEST_ASSERT_FALSE(encodeSmallestThreeQuat(qz, s3, &drop));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testGoldenFrameMatchesPythonVector);
  RUN_TEST(testDecodeGoldenFrame);
  RUN_TEST(testSingleBitFlipRejected);
  RUN_TEST(testSmallestThreeAllAxesAndSignFlip);
  RUN_TEST(testAltitudeOffsetBoundsAndSentinel);
  RUN_TEST(testPressure2PaAndPeerAge);
  RUN_TEST(testInvalidFlagsZeroOutPeerAndSensors);
  RUN_TEST(testBuilderSequenceOnlyIncrementsOnSuccess);
  RUN_TEST(testBinaryV3LogExtractsValidRecordsPastNoise);
  RUN_TEST(testZeroLengthQuatRejected);
  return UNITY_END();
}
