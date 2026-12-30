#include <unity.h>

#include "payload_record.cpp"
#include "restart_log.cpp"

using namespace rocket::payload;

void setUp() {}
void tearDown() {}

void testRecordEncodeDecodeAndCrcReject() {
  PofSamplePair samples[3] = {{100, 200}, {300, 400}, {4095, 0}};
  uint8_t buf[128];
  const size_t n = encodePayloadRecord(
      7, 123456789ULL, PayloadMode::kFlight4kHz, 0x01, samples, 3, buf, sizeof(buf));
  TEST_ASSERT_EQUAL_UINT32(20 + 12 + 4, static_cast<uint32_t>(n));

  DecodedRecordHeader hdr;
  const uint8_t *sample_ptr = nullptr;
  size_t total_len = 0;
  TEST_ASSERT_TRUE(decodePayloadRecord(buf, n, &hdr, &sample_ptr, &total_len));
  TEST_ASSERT_EQUAL_UINT32(7, hdr.seq);
  TEST_ASSERT_EQUAL_UINT64(123456789ULL, hdr.timestamp_us);
  TEST_ASSERT_EQUAL_UINT16(3, hdr.sample_count);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(PayloadMode::kFlight4kHz),
                          static_cast<uint8_t>(hdr.mode));
  TEST_ASSERT_EQUAL_UINT32(n, static_cast<uint32_t>(total_len));

  // Truncated frame must fail closed.
  TEST_ASSERT_FALSE(decodePayloadRecord(buf, n - 1, &hdr, &sample_ptr, &total_len));

  // Single-bit corruption must fail CRC-32.
  buf[22] ^= 0x04;
  TEST_ASSERT_FALSE(decodePayloadRecord(buf, n, &hdr, &sample_ptr, &total_len));
}

void testPreTriggerRingBufferIs32KbAndChronological() {
  TEST_ASSERT_EQUAL_UINT32(32000, static_cast<uint32_t>(PreTriggerRingBuffer::kBufferBytes));
  static PreTriggerRingBuffer ring;
  ring.reset();
  for (uint32_t i = 0; i < 8500; ++i) {
    ring.push({static_cast<uint16_t>(i & 0xFFFFU), static_cast<uint16_t>((i + 1) & 0xFFFFU)});
  }
  TEST_ASSERT_EQUAL_UINT32(8000, static_cast<uint32_t>(ring.count()));

  PofSamplePair first;
  TEST_ASSERT_TRUE(ring.popOldest(&first));
  TEST_ASSERT_EQUAL_UINT16(500, first.ch_meas);
  TEST_ASSERT_EQUAL_UINT16(501, first.ch_ref);
  TEST_ASSERT_EQUAL_UINT32(7999, static_cast<uint32_t>(ring.count()));
}

void testDualRateLiftoffAndLandingTransitions() {
  DualRateRecorderCore rec;
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kPadStandby),
                          static_cast<uint8_t>(rec.state()));
  // Brief 4 g bump < 100 ms does not trigger.
  TEST_ASSERT_FALSE(rec.updateAccel(100, 4.0f));
  TEST_ASSERT_FALSE(rec.updateAccel(180, 4.0f));
  TEST_ASSERT_FALSE(rec.updateAccel(190, 1.0f));

  // Sustained > 3 g for 100 ms triggers pre-trigger dump.
  TEST_ASSERT_FALSE(rec.updateAccel(1000, 3.5f));
  TEST_ASSERT_TRUE(rec.updateAccel(1100, 3.5f));
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kDumpingPreTrigger),
                          static_cast<uint8_t>(rec.state()));
  rec.markPreTriggerDumpComplete();
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kFlightCapture),
                          static_cast<uint8_t>(rec.state()));

  // Quiet for 60 s (and |omega| <= 5 dps when gyro valid) returns to PAD_STANDBY.
  rec.updateImu(50000, 1.02f, 1.0f, true);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kFlightCapture),
                          static_cast<uint8_t>(rec.state()));
  // High gyro resets landing quiet timer even if accel ~ 1 g.
  rec.updateImu(105000, 1.00f, 12.0f, true);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kFlightCapture),
                          static_cast<uint8_t>(rec.state()));
  rec.updateImu(110000, 0.99f, 0.8f, true);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kFlightCapture),
                          static_cast<uint8_t>(rec.state()));
  rec.updateImu(170000, 0.99f, 0.8f, true);
  TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(RecorderState::kPadStandby),
                          static_cast<uint8_t>(rec.state()));
}

void testCircularRestartLogOverflowAndCrc() {
  CircularRestartLog log;
  log.reset();
  for (uint32_t i = 0; i < 100; ++i) {
    log.append(i % 7, i * 100, 0);
  }
  TEST_ASSERT_EQUAL_UINT32(100, log.totalRestartCount());
  TEST_ASSERT_TRUE(log.overflowed());
  TEST_ASSERT_EQUAL_UINT32(64, log.retainedCount());

  uint8_t img[CircularRestartLog::kSerializedSize];
  TEST_ASSERT_EQUAL_UINT32(sizeof(img), static_cast<uint32_t>(log.serialize(img, sizeof(img))));

  CircularRestartLog decoded;
  TEST_ASSERT_TRUE(decoded.deserialize(img, sizeof(img)));
  TEST_ASSERT_EQUAL_UINT32(100, decoded.totalRestartCount());
  TEST_ASSERT_TRUE(decoded.overflowed());

  RestartLogEntry oldest;
  TEST_ASSERT_TRUE(decoded.entryAt(0, &oldest));
  TEST_ASSERT_EQUAL_UINT32(37, oldest.restart_index);

  img[50] ^= 0x80;
  TEST_ASSERT_FALSE(decoded.deserialize(img, sizeof(img)));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testRecordEncodeDecodeAndCrcReject);
  RUN_TEST(testPreTriggerRingBufferIs32KbAndChronological);
  RUN_TEST(testDualRateLiftoffAndLandingTransitions);
  RUN_TEST(testCircularRestartLogOverflowAndCrc);
  return UNITY_END();
}
