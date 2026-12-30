#include "payload_record.h"

#include <math.h>
#include <string.h>

namespace rocket {
namespace payload {

namespace {

void writeLeU16(uint8_t *p, uint16_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
}

void writeLeU32(uint8_t *p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

void writeLeU64(uint8_t *p, uint64_t v) {
  for (int i = 0; i < 8; ++i) {
    p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFFU);
  }
}

uint16_t readLeU16(const uint8_t *p) {
  return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                               (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t readLeU32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t readLeU64(const uint8_t *p) {
  uint64_t out = 0;
  for (int i = 0; i < 8; ++i) {
    out |= static_cast<uint64_t>(p[i]) << (i * 8);
  }
  return out;
}

}  // namespace

uint32_t crc32Ieee(const uint8_t *data, size_t len) {
  uint32_t crc = 0xFFFFFFFFU;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      if ((crc & 1U) != 0U) {
        crc = (crc >> 1) ^ 0xEDB88320U;
      } else {
        crc >>= 1;
      }
    }
  }
  return ~crc;
}

size_t encodePayloadRecord(uint32_t seq,
                           uint64_t timestamp_us,
                           PayloadMode mode,
                           uint8_t flags,
                           const PofSamplePair *samples,
                           uint16_t sample_count,
                           uint8_t *out,
                           size_t out_cap) {
  if (out == nullptr || (sample_count > 0 && samples == nullptr)) {
    return 0;
  }
  const size_t body_bytes = static_cast<size_t>(sample_count) * kSamplePairBytes;
  const size_t total_len = kRecordHeaderLen + body_bytes + kRecordCrcLen;
  if (out_cap < total_len) {
    return 0;
  }

  memcpy(out, kRecordMagic, sizeof(kRecordMagic));
  writeLeU32(out + 4, seq);
  writeLeU64(out + 8, timestamp_us);
  writeLeU16(out + 16, sample_count);
  out[18] = static_cast<uint8_t>(mode);
  out[19] = flags;

  size_t off = kRecordHeaderLen;
  for (uint16_t i = 0; i < sample_count; ++i) {
    writeLeU16(out + off, samples[i].ch_meas);
    writeLeU16(out + off + 2, samples[i].ch_ref);
    off += kSamplePairBytes;
  }

  const uint32_t crc = crc32Ieee(out, off);
  writeLeU32(out + off, crc);
  return total_len;
}

bool decodePayloadRecord(const uint8_t *data,
                         size_t data_len,
                         DecodedRecordHeader *out_header,
                         const uint8_t **out_samples_bytes,
                         size_t *out_total_len) {
  if (data == nullptr || data_len < (kRecordHeaderLen + kRecordCrcLen)) {
    return false;
  }
  if (memcmp(data, kRecordMagic, sizeof(kRecordMagic)) != 0) {
    return false;
  }

  const uint16_t sample_count = readLeU16(data + 16);
  const size_t body_bytes = static_cast<size_t>(sample_count) * kSamplePairBytes;
  const size_t total_len = kRecordHeaderLen + body_bytes + kRecordCrcLen;
  if (data_len < total_len) {
    return false;
  }

  const uint32_t expected_crc = crc32Ieee(data, total_len - kRecordCrcLen);
  const uint32_t actual_crc = readLeU32(data + total_len - kRecordCrcLen);
  if (expected_crc != actual_crc) {
    return false;
  }

  if (out_header != nullptr) {
    out_header->seq = readLeU32(data + 4);
    out_header->timestamp_us = readLeU64(data + 8);
    out_header->sample_count = sample_count;
    out_header->mode = static_cast<PayloadMode>(data[18]);
    out_header->flags = data[19];
  }
  if (out_samples_bytes != nullptr) {
    *out_samples_bytes = data + kRecordHeaderLen;
  }
  if (out_total_len != nullptr) {
    *out_total_len = total_len;
  }
  return true;
}

void PreTriggerRingBuffer::reset() {
  write_idx_ = 0;
  count_ = 0;
}

void PreTriggerRingBuffer::push(const PofSamplePair &sample) {
  ring_[write_idx_] = sample;
  write_idx_ = (write_idx_ + 1U) % kCapacitySamples;
  if (count_ < kCapacitySamples) {
    count_++;
  }
}

bool PreTriggerRingBuffer::popOldest(PofSamplePair *out) {
  if (count_ == 0 || out == nullptr) {
    return false;
  }
  const size_t oldest = (write_idx_ + kCapacitySamples - count_) % kCapacitySamples;
  *out = ring_[oldest];
  count_--;
  return true;
}

DualRateRecorderCore::DualRateRecorderCore(const RecorderConfig &cfg) : cfg_(cfg) {}

void DualRateRecorderCore::reset() {
  state_ = RecorderState::kPadStandby;
  liftoff_timing_ = false;
  liftoff_start_ms_ = 0;
  landing_timing_ = false;
  landing_start_ms_ = 0;
  decimate_counter_ = 0;
}

void DualRateRecorderCore::resetTimers() {
  liftoff_timing_ = false;
  landing_timing_ = false;
}

bool DualRateRecorderCore::updateAccel(uint32_t now_ms, float accel_mag_g) {
  return updateImu(now_ms, accel_mag_g, 0.0f, false);
}

bool DualRateRecorderCore::updateImu(uint32_t now_ms,
                                     float accel_mag_g,
                                     float gyro_mag_dps,
                                     bool gyro_valid) {
  if (!isfinite(accel_mag_g) || (gyro_valid && !isfinite(gyro_mag_dps))) {
    resetTimers();
    return false;
  }

  if (state_ == RecorderState::kPadStandby) {
    if (accel_mag_g >= cfg_.liftoff_accel_g) {
      if (!liftoff_timing_) {
        liftoff_timing_ = true;
        liftoff_start_ms_ = now_ms;
      }
      if (static_cast<uint32_t>(now_ms - liftoff_start_ms_) >= cfg_.liftoff_hold_ms) {
        state_ = RecorderState::kDumpingPreTrigger;
        liftoff_timing_ = false;
        landing_timing_ = false;
        return true;
      }
    } else {
      liftoff_timing_ = false;
    }
    return false;
  }

  if (state_ == RecorderState::kFlightCapture) {
    const bool accel_quiet = fabsf(accel_mag_g - 1.0f) <= cfg_.landing_accel_tol_g;
    const bool gyro_quiet = !gyro_valid || (gyro_mag_dps <= cfg_.landing_gyro_max_dps);
    if (accel_quiet && gyro_quiet) {
      if (!landing_timing_) {
        landing_timing_ = true;
        landing_start_ms_ = now_ms;
      }
      if (static_cast<uint32_t>(now_ms - landing_start_ms_) >= cfg_.landing_hold_ms) {
        state_ = RecorderState::kPadStandby;
        landing_timing_ = false;
        decimate_counter_ = 0;
      }
    } else {
      landing_timing_ = false;
    }
  }
  return false;
}

void DualRateRecorderCore::markPreTriggerDumpComplete() {
  if (state_ == RecorderState::kDumpingPreTrigger) {
    state_ = RecorderState::kFlightCapture;
    landing_timing_ = false;
  }
}

bool DualRateRecorderCore::shouldLogPadSample() {
  if (cfg_.decimate_factor_50hz == 0) {
    return true;
  }
  decimate_counter_++;
  if (decimate_counter_ >= cfg_.decimate_factor_50hz) {
    decimate_counter_ = 0;
    return true;
  }
  return false;
}

}  // namespace payload
}  // namespace rocket
