#include "storage/sd_bin_logger.h"

#include <Arduino.h>
#include <Preferences.h>
#include <stdio.h>
#include <string.h>

#include "model/flight_types.h"

namespace rocket {
namespace storage {

namespace {
constexpr uint32_t kFlushIntervalMs = 1000;
constexpr uint32_t kRetryIntervalMs = 3000;
constexpr uint8_t kMaxConsecutiveErrors = 5;
constexpr const char *kNvsNamespace = "rk27_sd";
}  // namespace

SdBinLogger::SdBinLogger(const char *file_prefix)
    : file_prefix_(file_prefix), spi_(FSPI) {}

bool SdBinLogger::begin(int sck, int miso, int mosi, int cs) {
  sck_ = sck;
  miso_ = miso;
  mosi_ = mosi;
  cs_ = cs;
  buffered_bytes_ = 0;
  dirty_since_flush_ = false;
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

  // O(1) index lookup via NVS, falling forward if card was swapped or index exists.
  uint32_t start_idx = 1;
  Preferences prefs;
  if (prefs.begin(kNvsNamespace, true)) {
    const uint32_t last_idx = prefs.getUInt(file_prefix_, 0);
    if (last_idx >= 1 && last_idx < 9999) {
      start_idx = last_idx + 1;
    }
    prefs.end();
  }

  char path[32];
  for (uint32_t offset = 0; offset < 9999; ++offset) {
    const uint32_t idx = ((start_idx - 1U + offset) % 9999U) + 1U;
    snprintf(path, sizeof(path), "/%s_%04u.bin", file_prefix_, static_cast<unsigned>(idx));
    if (!SD.exists(path)) {
      file_ = SD.open(path, FILE_WRITE);
      if (!file_) {
        SD.end();
        return false;
      }
      if (prefs.begin(kNvsNamespace, false)) {
        prefs.putUInt(file_prefix_, idx);
        prefs.end();
      }
      ready_ = true;
      dirty_since_flush_ = false;
      consecutive_errors_ = 0;
      last_flush_ms_ = millis();
      return true;
    }
  }
  SD.end();
  return false;
}

bool SdBinLogger::writeBuffer(uint32_t now_ms, bool sync_flush) {
  if (!ready_ || !file_) {
    buffered_bytes_ = 0;
    dirty_since_flush_ = false;
    return false;
  }

  bool ok = true;
  if (buffered_bytes_ > 0) {
    const size_t written = file_.write(buffer_, buffered_bytes_);
    ok = (written == buffered_bytes_);
    if (ok) {
      frames_written_ += static_cast<uint32_t>(buffered_bytes_ / protocol::kTelemetryV3FrameLength);
      dirty_since_flush_ = true;
      consecutive_errors_ = 0;
    } else {
      write_errors_++;
      consecutive_errors_++;
      if (consecutive_errors_ >= kMaxConsecutiveErrors) {
        file_.close();
        SD.end();
        ready_ = false;
        dirty_since_flush_ = false;
        last_retry_ms_ = now_ms;
      }
    }
    buffered_bytes_ = 0;
  }

  if (ok && ready_ && sync_flush && dirty_since_flush_) {
    file_.flush();
    dirty_since_flush_ = false;
    last_flush_ms_ = now_ms;
  }
  return ok;
}

bool SdBinLogger::flushNow(uint32_t now_ms) {
  return writeBuffer(now_ms, true);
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
    const bool due_flush = core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs;
    (void)writeBuffer(now_ms, due_flush);
    if (!ready_) {
      return;
    }
  }
  memcpy(buffer_ + buffered_bytes_, frame, protocol::kTelemetryV3FrameLength);
  buffered_bytes_ += protocol::kTelemetryV3FrameLength;
  if (buffered_bytes_ >= sizeof(buffer_)) {
    const bool due_flush = core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs;
    (void)writeBuffer(now_ms, due_flush);
  } else if (core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs) {
    (void)writeBuffer(now_ms, true);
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
  if ((buffered_bytes_ > 0 || dirty_since_flush_) &&
      core::elapsedMs(now_ms, last_flush_ms_) >= kFlushIntervalMs) {
    (void)writeBuffer(now_ms, true);
  }
}

}  // namespace storage
}  // namespace rocket
