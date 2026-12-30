#pragma once

#include <SD.h>
#include <SPI.h>
#include <stddef.h>
#include <stdint.h>

#include <TelemetryV3.h>

namespace rocket {
namespace storage {

// Non-blocking append-only 50 Hz binary v3 SD logger (40 x 104 B = 4160 B batch buffer).
// Separates write() from file_.flush() (1 s cadence or explicit state-transition flushNow())
// and caches the next log index in NVS for O(1) startup/remount.
class SdBinLogger {
 public:
  explicit SdBinLogger(const char *file_prefix);

  bool begin(int sck, int miso, int mosi, int cs);
  void appendFrame(const uint8_t frame[protocol::kTelemetryV3FrameLength], uint32_t now_ms);
  void pollFlush(uint32_t now_ms);
  bool flushNow(uint32_t now_ms);

  bool isReady() const { return ready_; }
  uint32_t writeErrors() const { return write_errors_; }
  uint32_t framesWritten() const { return frames_written_; }

 private:
  bool mountAndOpen();
  bool writeBuffer(uint32_t now_ms, bool sync_flush);

  const char *file_prefix_;
  SPIClass spi_;
  File file_;
  int sck_ = -1;
  int miso_ = -1;
  int mosi_ = -1;
  int cs_ = -1;

  static constexpr size_t kBatchFrames = 40;
  static constexpr size_t kBufferBytes = kBatchFrames * protocol::kTelemetryV3FrameLength;
  uint8_t buffer_[kBufferBytes] = {0};
  size_t buffered_bytes_ = 0;

  bool ready_ = false;
  bool dirty_since_flush_ = false;
  uint32_t last_flush_ms_ = 0;
  uint32_t last_retry_ms_ = 0;
  uint32_t write_errors_ = 0;
  uint32_t frames_written_ = 0;
  uint8_t consecutive_errors_ = 0;
};

}  // namespace storage
}  // namespace rocket
