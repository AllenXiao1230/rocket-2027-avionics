#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace payload {

constexpr size_t kRestartLogEntries = 64;
constexpr uint8_t kRestartLogMagic[4] = {'R', 'S', 'T', '1'};
constexpr uint32_t kRestartOverflowFlag = 1U << 0;

struct RestartLogEntry {
  uint32_t restart_index = 0;    // 1-based monotonic counter
  uint32_t reset_reason = 0;     // Platform reset reason code
  uint32_t uptime_ms_prev = 0;   // Optional previous uptime marker
  uint32_t flags = 0;
};

// Fixed-size circular restart_log.bin image (N=64 entries + monotonic count + overflow + CRC-32).
class CircularRestartLog {
 public:
  // Header(16) + 64 * Entry(16) + CRC32(4) = 1044 bytes.
  static constexpr size_t kSerializedSize = 16 + (kRestartLogEntries * 16) + 4;

  void reset();
  void append(uint32_t reset_reason, uint32_t uptime_ms_prev = 0, uint32_t flags = 0);

  size_t serialize(uint8_t *out, size_t out_cap) const;
  bool deserialize(const uint8_t *data, size_t len);

  uint32_t totalRestartCount() const { return total_restart_count_; }
  bool overflowed() const { return (header_flags_ & kRestartOverflowFlag) != 0U; }
  uint32_t retainedCount() const {
    return total_restart_count_ < kRestartLogEntries
               ? total_restart_count_
               : static_cast<uint32_t>(kRestartLogEntries);
  }
  bool entryAt(size_t oldest_idx, RestartLogEntry *out) const;

 private:
  uint32_t total_restart_count_ = 0;
  uint32_t header_flags_ = 0;
  RestartLogEntry entries_[kRestartLogEntries];
};

}  // namespace payload
}  // namespace rocket
