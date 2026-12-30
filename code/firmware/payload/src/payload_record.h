#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace payload {

constexpr uint8_t kRecordMagic[4] = {'P', 'O', 'F', '1'};
constexpr size_t kRecordHeaderLen = 20;  // magic(4)+seq(4)+ts_us(8)+count(2)+mode(1)+flags(1)
constexpr size_t kRecordCrcLen = 4;
constexpr size_t kSamplePairBytes = 4;   // ch_meas(u16 LE) + ch_ref(u16 LE)

enum class PayloadMode : uint8_t {
  kPad50Hz = 0,
  kPreTrigger4kHz = 1,
  kFlight4kHz = 2,
};

struct PofSamplePair {
  uint16_t ch_meas = 0;
  uint16_t ch_ref = 0;
};

struct DecodedRecordHeader {
  uint32_t seq = 0;
  uint64_t timestamp_us = 0;
  uint16_t sample_count = 0;
  PayloadMode mode = PayloadMode::kPad50Hz;
  uint8_t flags = 0;
};

uint32_t crc32Ieee(const uint8_t *data, size_t len);

// Encodes one self-verifying append-only block:
//   magic(4) + seq(4) + timestamp_us(8) + sample_count(2) + mode(1) + flags(1) + samples(N*4) + crc32(4)
size_t encodePayloadRecord(uint32_t seq,
                           uint64_t timestamp_us,
                           PayloadMode mode,
                           uint8_t flags,
                           const PofSamplePair *samples,
                           uint16_t sample_count,
                           uint8_t *out,
                           size_t out_cap);

// Validates magic + length + IEEE CRC-32 before returning header and sample pointer.
bool decodePayloadRecord(const uint8_t *data,
                         size_t data_len,
                         DecodedRecordHeader *out_header,
                         const uint8_t **out_samples_bytes,
                         size_t *out_total_len);

// Static 32 KB SRAM ring buffer (8,000 dual-ch 16-bit pairs = 2.0 s @ 4 kHz). Zero PSRAM / zero heap.
class PreTriggerRingBuffer {
 public:
  static constexpr size_t kCapacitySamples = 8000;
  static constexpr size_t kBufferBytes = kCapacitySamples * sizeof(PofSamplePair);

  void reset();
  void push(const PofSamplePair &sample);
  size_t count() const { return count_; }
  bool empty() const { return count_ == 0; }
  bool popOldest(PofSamplePair *out);

 private:
  PofSamplePair ring_[kCapacitySamples];
  size_t write_idx_ = 0;
  size_t count_ = 0;
};

enum class RecorderState : uint8_t {
  kPadStandby = 0,
  kDumpingPreTrigger = 1,
  kFlightCapture = 2,
};

struct RecorderConfig {
  float liftoff_accel_g = 3.0f;
  uint32_t liftoff_hold_ms = 100;
  float landing_accel_tol_g = 0.15f;  // |a - 1.0 g| < tol
  float landing_gyro_max_dps = 5.0f;  // |omega| <= 5 dps when gyro valid
  uint32_t landing_hold_ms = 60000;
  uint16_t decimate_factor_50hz = 80;  // 4000 Hz / 80 = 50 Hz
};

// Dual-rate autonomous recorder core:
//   - PAD_STANDBY: emits decimated 50 Hz samples while keeping 2 s 4 kHz pre-trigger ring.
//   - On >3 g for 100 ms: transitions to DUMPING_PRETRIGGER -> FLIGHT_CAPTURE (4 kHz).
//   - On quiet |a-1g| <= 0.15 g (and |omega| <= 5 dps when valid) for 60 s: returns to PAD_STANDBY.
class DualRateRecorderCore {
 public:
  explicit DualRateRecorderCore(const RecorderConfig &cfg = RecorderConfig());

  void reset();
  RecorderState state() const { return state_; }
  // Returns true if liftoff trigger fired on this accel update.
  bool updateAccel(uint32_t now_ms, float accel_mag_g);
  // Full 6-axis IMU update (gyro check active when gyro_valid == true).
  bool updateImu(uint32_t now_ms, float accel_mag_g, float gyro_mag_dps, bool gyro_valid);
  void resetTimers();
  void markPreTriggerDumpComplete();
  // Returns true when sample should be logged at current pad 50 Hz decimation rate.
  bool shouldLogPadSample();

 private:
  RecorderConfig cfg_;
  RecorderState state_ = RecorderState::kPadStandby;
  bool liftoff_timing_ = false;
  uint32_t liftoff_start_ms_ = 0;
  bool landing_timing_ = false;
  uint32_t landing_start_ms_ = 0;
  uint16_t decimate_counter_ = 0;
};

}  // namespace payload
}  // namespace rocket
