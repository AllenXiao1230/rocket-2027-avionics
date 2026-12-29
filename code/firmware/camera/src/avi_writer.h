#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace rocket {
namespace camera {

// Minimal, zero-heap RIFF/AVI 1.0 MJPEG container helper.
// Produces standard playable .avi clips with an idx1 frame index on close.
static constexpr size_t kAviHeaderSize = 224;
static constexpr size_t kAviChunkHeaderSize = 8;
static constexpr size_t kAviIndexEntrySize = 16;

struct AviHeaderParams {
  uint32_t width = 640;
  uint32_t height = 480;
  uint32_t fps = 10;
  uint32_t total_frames = 0;
  uint32_t movi_data_bytes = 0;   // Sum of (8 + even_padded_len) for all frames.
  uint32_t max_frame_bytes = 0;
  uint32_t idx1_bytes = 0;        // 16 * total_frames (excluding 8-byte idx1 header).
  bool has_index = false;
};

inline void writeLe16(uint8_t *dst, uint16_t value) {
  dst[0] = static_cast<uint8_t>(value & 0xFFU);
  dst[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
}

inline void writeLe32(uint8_t *dst, uint32_t value) {
  dst[0] = static_cast<uint8_t>(value & 0xFFU);
  dst[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
  dst[2] = static_cast<uint8_t>((value >> 16) & 0xFFU);
  dst[3] = static_cast<uint8_t>((value >> 24) & 0xFFU);
}

inline void writeFourCc(uint8_t *dst, const char fcc[4]) {
  memcpy(dst, fcc, 4);
}

inline void buildAviHeader(uint8_t out[kAviHeaderSize],
                           const AviHeaderParams &p) {
  memset(out, 0, kAviHeaderSize);

  const uint32_t safe_fps = p.fps > 0 ? p.fps : 10;
  const uint32_t us_per_frame = 1000000U / safe_fps;
  const uint32_t movi_list_size = 4U + p.movi_data_bytes;
  const uint32_t idx1_total = p.has_index ? (8U + p.idx1_bytes) : 0U;
  const uint32_t riff_size = (kAviHeaderSize - 8U) + p.movi_data_bytes + idx1_total;
  const uint32_t suggested_buf = p.max_frame_bytes > 0 ? p.max_frame_bytes : 65536U;
  const uint32_t max_bytes_per_sec = suggested_buf * safe_fps;

  // RIFF header (0..11)
  writeFourCc(out + 0, "RIFF");
  writeLe32(out + 4, riff_size);
  writeFourCc(out + 8, "AVI ");

  // LIST hdrl (12..211, size = 192)
  writeFourCc(out + 12, "LIST");
  writeLe32(out + 16, 192U);
  writeFourCc(out + 20, "hdrl");

  // avih (24..87, 56-byte MainAVIHeader)
  writeFourCc(out + 24, "avih");
  writeLe32(out + 28, 56U);
  writeLe32(out + 32, us_per_frame);
  writeLe32(out + 36, max_bytes_per_sec);
  writeLe32(out + 40, 0U);
  writeLe32(out + 44, p.has_index ? 0x00000010U : 0U);  // AVIF_HASINDEX
  writeLe32(out + 48, p.total_frames);
  writeLe32(out + 52, 0U);
  writeLe32(out + 56, 1U);  // dwStreams
  writeLe32(out + 60, suggested_buf);
  writeLe32(out + 64, p.width);
  writeLe32(out + 68, p.height);

  // LIST strl (88..211, size = 116)
  writeFourCc(out + 88, "LIST");
  writeLe32(out + 92, 116U);
  writeFourCc(out + 96, "strl");

  // strh (100..163, 56-byte AVIStreamHeader)
  writeFourCc(out + 100, "strh");
  writeLe32(out + 104, 56U);
  writeFourCc(out + 108, "vids");
  writeFourCc(out + 112, "MJPG");
  writeLe32(out + 116, 0U);
  writeLe32(out + 120, 0U);
  writeLe32(out + 124, 0U);
  writeLe32(out + 128, 1U);          // dwScale
  writeLe32(out + 132, safe_fps);    // dwRate
  writeLe32(out + 136, 0U);          // dwStart
  writeLe32(out + 140, p.total_frames);
  writeLe32(out + 144, suggested_buf);
  writeLe32(out + 148, 0xFFFFFFFFU);  // dwQuality = default
  writeLe32(out + 152, 0U);
  writeLe16(out + 156, 0U);
  writeLe16(out + 158, 0U);
  writeLe16(out + 160, static_cast<uint16_t>(p.width));
  writeLe16(out + 162, static_cast<uint16_t>(p.height));

  // strf (164..211, 40-byte BITMAPINFOHEADER)
  writeFourCc(out + 164, "strf");
  writeLe32(out + 168, 40U);
  writeLe32(out + 172, 40U);
  writeLe32(out + 176, p.width);
  writeLe32(out + 180, p.height);
  writeLe16(out + 184, 1U);   // biPlanes
  writeLe16(out + 186, 24U);  // biBitCount
  writeFourCc(out + 188, "MJPG");
  writeLe32(out + 192, p.width * p.height * 3U);

  // LIST movi (212..223)
  writeFourCc(out + 212, "LIST");
  writeLe32(out + 216, movi_list_size);
  writeFourCc(out + 220, "movi");
}

inline void buildVideoChunkHeader(uint8_t out[kAviChunkHeaderSize],
                                  uint32_t jpeg_len) {
  writeFourCc(out + 0, "00dc");
  writeLe32(out + 4, jpeg_len);
}

inline void buildIndexEntry(uint8_t out[kAviIndexEntrySize],
                            uint32_t movi_rel_offset,
                            uint32_t jpeg_len) {
  writeFourCc(out + 0, "00dc");
  writeLe32(out + 4, 0x00000010U);  // AVIIF_KEYFRAME
  writeLe32(out + 8, movi_rel_offset);
  writeLe32(out + 12, jpeg_len);
}

}  // namespace camera
}  // namespace rocket
