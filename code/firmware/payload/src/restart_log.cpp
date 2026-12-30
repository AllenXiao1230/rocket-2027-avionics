#include "restart_log.h"

#include <string.h>

#include "payload_record.h"

namespace rocket {
namespace payload {

namespace {
void rlWriteLeU32(uint8_t *p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v & 0xFFU);
  p[1] = static_cast<uint8_t>((v >> 8) & 0xFFU);
  p[2] = static_cast<uint8_t>((v >> 16) & 0xFFU);
  p[3] = static_cast<uint8_t>((v >> 24) & 0xFFU);
}

uint32_t rlReadLeU32(const uint8_t *p) {
  return static_cast<uint32_t>(p[0]) |
         (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}
}  // namespace

void CircularRestartLog::reset() {
  total_restart_count_ = 0;
  header_flags_ = 0;
  for (size_t i = 0; i < kRestartLogEntries; ++i) {
    entries_[i] = RestartLogEntry{};
  }
}

void CircularRestartLog::append(uint32_t reset_reason,
                                uint32_t uptime_ms_prev,
                                uint32_t flags) {
  const size_t slot = total_restart_count_ % kRestartLogEntries;
  total_restart_count_++;
  if (total_restart_count_ > kRestartLogEntries) {
    header_flags_ |= kRestartOverflowFlag;
  }
  entries_[slot].restart_index = total_restart_count_;
  entries_[slot].reset_reason = reset_reason;
  entries_[slot].uptime_ms_prev = uptime_ms_prev;
  entries_[slot].flags = flags;
}

size_t CircularRestartLog::serialize(uint8_t *out, size_t out_cap) const {
  if (out == nullptr || out_cap < kSerializedSize) {
    return 0;
  }
  memcpy(out, kRestartLogMagic, sizeof(kRestartLogMagic));
  rlWriteLeU32(out + 4, total_restart_count_);
  rlWriteLeU32(out + 8, header_flags_);
  rlWriteLeU32(out + 12, static_cast<uint32_t>(kRestartLogEntries));

  size_t off = 16;
  for (size_t i = 0; i < kRestartLogEntries; ++i) {
    rlWriteLeU32(out + off + 0, entries_[i].restart_index);
    rlWriteLeU32(out + off + 4, entries_[i].reset_reason);
    rlWriteLeU32(out + off + 8, entries_[i].uptime_ms_prev);
    rlWriteLeU32(out + off + 12, entries_[i].flags);
    off += 16;
  }
  const uint32_t crc = crc32Ieee(out, off);
  rlWriteLeU32(out + off, crc);
  return kSerializedSize;
}

bool CircularRestartLog::deserialize(const uint8_t *data, size_t len) {
  if (data == nullptr || len != kSerializedSize) {
    return false;
  }
  if (memcmp(data, kRestartLogMagic, sizeof(kRestartLogMagic)) != 0) {
    return false;
  }
  const uint32_t expected_crc = crc32Ieee(data, kSerializedSize - 4);
  const uint32_t actual_crc = rlReadLeU32(data + kSerializedSize - 4);
  if (expected_crc != actual_crc) {
    return false;
  }
  if (rlReadLeU32(data + 12) != kRestartLogEntries) {
    return false;
  }

  total_restart_count_ = rlReadLeU32(data + 4);
  header_flags_ = rlReadLeU32(data + 8);
  size_t off = 16;
  for (size_t i = 0; i < kRestartLogEntries; ++i) {
    entries_[i].restart_index = rlReadLeU32(data + off + 0);
    entries_[i].reset_reason = rlReadLeU32(data + off + 4);
    entries_[i].uptime_ms_prev = rlReadLeU32(data + off + 8);
    entries_[i].flags = rlReadLeU32(data + off + 12);
    off += 16;
  }
  return true;
}

bool CircularRestartLog::entryAt(size_t oldest_idx, RestartLogEntry *out) const {
  const uint32_t count = retainedCount();
  if (out == nullptr || oldest_idx >= count) {
    return false;
  }
  const size_t start = total_restart_count_ > kRestartLogEntries
                           ? (total_restart_count_ % kRestartLogEntries)
                           : 0;
  const size_t slot = (start + oldest_idx) % kRestartLogEntries;
  *out = entries_[slot];
  return true;
}

}  // namespace payload
}  // namespace rocket
