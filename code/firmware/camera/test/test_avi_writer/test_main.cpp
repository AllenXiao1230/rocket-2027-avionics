#include <stdint.h>
#include <string.h>
#include <unity.h>

#include "avi_writer.h"

namespace {

using namespace rocket::camera;

uint16_t readLe16(const uint8_t *src) {
  return static_cast<uint16_t>(static_cast<uint16_t>(src[0]) |
                               (static_cast<uint16_t>(src[1]) << 8));
}

uint32_t readLe32(const uint8_t *src) {
  return static_cast<uint32_t>(src[0]) |
         (static_cast<uint32_t>(src[1]) << 8) |
         (static_cast<uint32_t>(src[2]) << 16) |
         (static_cast<uint32_t>(src[3]) << 24);
}

}  // namespace

void setUp() {}
void tearDown() {}

void testAviHeaderWithoutIndex() {
  AviHeaderParams p;
  p.width = 640;
  p.height = 480;
  p.fps = 20;
  p.total_frames = 10;
  p.movi_data_bytes = 1000;
  p.max_frame_bytes = 256;
  p.idx1_bytes = 0;
  p.has_index = false;

  uint8_t hdr[kAviHeaderSize];
  buildAviHeader(hdr, p);

  TEST_ASSERT_EQUAL_MEMORY("RIFF", hdr + 0, 4);
  TEST_ASSERT_EQUAL_UINT32((kAviHeaderSize - 8U) + 1000U, readLe32(hdr + 4));
  TEST_ASSERT_EQUAL_MEMORY("AVI ", hdr + 8, 4);

  TEST_ASSERT_EQUAL_MEMORY("LIST", hdr + 12, 4);
  TEST_ASSERT_EQUAL_UINT32(192U, readLe32(hdr + 16));
  TEST_ASSERT_EQUAL_MEMORY("hdrl", hdr + 20, 4);

  TEST_ASSERT_EQUAL_MEMORY("avih", hdr + 24, 4);
  TEST_ASSERT_EQUAL_UINT32(56U, readLe32(hdr + 28));
  TEST_ASSERT_EQUAL_UINT32(50000U, readLe32(hdr + 32));   // 1e6 / 20 fps
  TEST_ASSERT_EQUAL_UINT32(5120U, readLe32(hdr + 36));    // 256 * 20
  TEST_ASSERT_EQUAL_UINT32(0U, readLe32(hdr + 44));       // no AVIF_HASINDEX
  TEST_ASSERT_EQUAL_UINT32(10U, readLe32(hdr + 48));
  TEST_ASSERT_EQUAL_UINT32(1U, readLe32(hdr + 56));       // dwStreams
  TEST_ASSERT_EQUAL_UINT32(256U, readLe32(hdr + 60));
  TEST_ASSERT_EQUAL_UINT32(640U, readLe32(hdr + 64));
  TEST_ASSERT_EQUAL_UINT32(480U, readLe32(hdr + 68));

  TEST_ASSERT_EQUAL_MEMORY("LIST", hdr + 88, 4);
  TEST_ASSERT_EQUAL_UINT32(116U, readLe32(hdr + 92));
  TEST_ASSERT_EQUAL_MEMORY("strl", hdr + 96, 4);

  TEST_ASSERT_EQUAL_MEMORY("strh", hdr + 100, 4);
  TEST_ASSERT_EQUAL_MEMORY("vids", hdr + 108, 4);
  TEST_ASSERT_EQUAL_MEMORY("MJPG", hdr + 112, 4);
  TEST_ASSERT_EQUAL_UINT32(1U, readLe32(hdr + 128));
  TEST_ASSERT_EQUAL_UINT32(20U, readLe32(hdr + 132));
  TEST_ASSERT_EQUAL_UINT32(10U, readLe32(hdr + 140));
  TEST_ASSERT_EQUAL_UINT16(640U, readLe16(hdr + 160));
  TEST_ASSERT_EQUAL_UINT16(480U, readLe16(hdr + 162));

  TEST_ASSERT_EQUAL_MEMORY("strf", hdr + 164, 4);
  TEST_ASSERT_EQUAL_UINT32(40U, readLe32(hdr + 168));
  TEST_ASSERT_EQUAL_UINT32(640U, readLe32(hdr + 176));
  TEST_ASSERT_EQUAL_UINT32(480U, readLe32(hdr + 180));
  TEST_ASSERT_EQUAL_UINT16(1U, readLe16(hdr + 184));
  TEST_ASSERT_EQUAL_UINT16(24U, readLe16(hdr + 186));
  TEST_ASSERT_EQUAL_MEMORY("MJPG", hdr + 188, 4);
  TEST_ASSERT_EQUAL_UINT32(640U * 480U * 3U, readLe32(hdr + 192));

  TEST_ASSERT_EQUAL_MEMORY("LIST", hdr + 212, 4);
  TEST_ASSERT_EQUAL_UINT32(1004U, readLe32(hdr + 216));   // 4 + movi_data_bytes
  TEST_ASSERT_EQUAL_MEMORY("movi", hdr + 220, 4);
}

void testAviHeaderWithIndexAndZeroFpsFallback() {
  AviHeaderParams p;
  p.width = 320;
  p.height = 240;
  p.fps = 0;  // Must fall back to 10 fps safely without divide-by-zero.
  p.total_frames = 5;
  p.movi_data_bytes = 500;
  p.max_frame_bytes = 0;  // Must fall back to 65536 suggested buffer.
  p.idx1_bytes = p.total_frames * kAviIndexEntrySize;
  p.has_index = true;

  uint8_t hdr[kAviHeaderSize];
  buildAviHeader(hdr, p);

  TEST_ASSERT_EQUAL_UINT32((kAviHeaderSize - 8U) + 500U + 8U + 80U, readLe32(hdr + 4));
  TEST_ASSERT_EQUAL_UINT32(100000U, readLe32(hdr + 32));      // 1e6 / 10 fps fallback
  TEST_ASSERT_EQUAL_UINT32(0x00000010U, readLe32(hdr + 44));  // AVIF_HASINDEX
  TEST_ASSERT_EQUAL_UINT32(65536U, readLe32(hdr + 60));
  TEST_ASSERT_EQUAL_UINT32(10U, readLe32(hdr + 132));
}

void testVideoChunkHeader() {
  uint8_t chunk[kAviChunkHeaderSize];
  buildVideoChunkHeader(chunk, 0x12345678U);
  TEST_ASSERT_EQUAL_MEMORY("00dc", chunk + 0, 4);
  TEST_ASSERT_EQUAL_UINT32(0x12345678U, readLe32(chunk + 4));
}

void testIndexEntry() {
  uint8_t entry[kAviIndexEntrySize];
  buildIndexEntry(entry, 4096U, 1500U);
  TEST_ASSERT_EQUAL_MEMORY("00dc", entry + 0, 4);
  TEST_ASSERT_EQUAL_UINT32(0x00000010U, readLe32(entry + 4));  // AVIIF_KEYFRAME
  TEST_ASSERT_EQUAL_UINT32(4096U, readLe32(entry + 8));
  TEST_ASSERT_EQUAL_UINT32(1500U, readLe32(entry + 12));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(testAviHeaderWithoutIndex);
  RUN_TEST(testAviHeaderWithIndexAndZeroFpsFallback);
  RUN_TEST(testVideoChunkHeader);
  RUN_TEST(testIndexEntry);
  return UNITY_END();
}
