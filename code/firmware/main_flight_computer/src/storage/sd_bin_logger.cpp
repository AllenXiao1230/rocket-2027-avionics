#include "storage/sd_bin_logger.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "model/flight_types.h"

namespace rocket {
namespace storage {

namespace {
constexpr uint32_t kFlushIntervalMs = 250;
constexpr uint32_t kRetryIntervalMs = 3000;
constexpr uint8_t kMaxConsecutiveErrors = 5;
}  // namespace

SdBinLogger::SdBinLogger(const char *file_prefix)
    : file_prefix_(file_prefix), spi_(FSPI) {}

bool SdBinLogger::begin(int sck, int miso, int mosi, int cs) {
  sck_ = sck;
  miso_ = miso;
  mosi_ = mosi;
  cs_ = cs;
  buffered_bytes_ = 0;
  last_retry_ms_ = millis();
  spi_.begin(sck_, miso_, mosi_, cs_);
  return mountAndOpen();
}

bool SdBinLogger::mountAndOpen() {
  ready_ = false;
  if (file_) {
    file_.close();
  }
  if (!SD.begin(cs_, spi_, 16000000)) {
    return false;
  }

  char path[32];
  for (uint32_t idx = 1; idx <= 9999; ++idx) {
    snprintf(path, sizeof(path), "/%s_%04u.bin", file_prefix_, static_cast<unsigned>(idx));
    if (!SD.exists(path)) {
      file_ = SD.open(path, FILE_WRITE);
      if (!file_) {
        SD.end();
        return false;
      }
      ready_ = true;
      consecutive_errors_ = 0;
      last_flush_ms_ = millis();
      return true;
    }
  }
  SD.end();
  return false;
}

bool SdBinLogger::flushBuffer(uint32_t now_ms) {
  if (!ready_ || !file_ || buffered_bytes_ == 0) {
    buffered_bytes_ = 0;
    return ready_;
  }
  const size_t written = file_.write(buffer_, buffered_bytes_);
  const bool ok = (written == buffered_bytes_);
  if (ok) {
    file_.flush();
    frames_written_ += static_cast<uint32_t>(buffered_bytes_ / protocol::kTelemetryV3FrameLength);
    consecutive_errors_ = 0;
  } else {
    write_errors_++;
    consecutive_errors_++;
    if (consecutive_errors_ >= kMaxConsecutiveErrors) {
      file_.close();
      SD.end();
      ready_ = false;
      last_retry_ms_ = now_ms;
    }
  }
  buffered_bytes_ = 0;
  last_flush_ms_ = now_ms;
  return ok;
}

void SdBinLogger::appendFrame(const uint8_t frame[protocol::kTelemetryV3FrameLength],
                              uint32_t now_ms) {
  if (!ready_) {
    if (core::elapsedMs(now_ms, last_retry_ms_) >= kRetryIntervalMs) {
      last_retry_ms_ = now_ms;
      (void)mountAndOpen();
    }
    return;
  }
  if (buffered_bytes_ + protocol::kTelemetryV3FrameLength > sizeof(buffer_)) {
    (void)flushBuffer(now_ms);
    if (!ready_) {
      return;
    }
  }
  memcpy(buffer_ + buffered_bytes_, frame, protocol::kTelemetryV3FrameLength);
  buffered_bytes_ += protocol::kTelemetryV3FrameLength;
  if (buffered_bytes_ >= sizeof(buffer_) ||
      core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs) {
    (void)flushBuffer(now_ms);
  }
}

void SdBinLogger::pollFlush(uint32_t now_ms) {
  if (!ready_) {
    if (core::elapsedMs(now_ms, last_retry_ms_) >= kRetryIntervalMs) {
      last_retry_ms_ = now_ms;
      (void)mountAndOpen();
    }
    return;
  }
  if (buffered_bytes_ > 0 && core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs) {
    (void)flushBuffer(now_ms);
  }
}

}  // namespace storage
}  // namespace rocket
