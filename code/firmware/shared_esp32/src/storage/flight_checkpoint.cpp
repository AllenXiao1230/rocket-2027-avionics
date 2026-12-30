#include "storage/flight_checkpoint.h"

#include <Preferences.h>
#include <math.h>
#include <stddef.h>
#include <string.h>

namespace rocket {
namespace storage {

namespace {

constexpr uint32_t kCheckpointMagic = 0x524B3237U;  // "RK27"

struct RawCheckpoint {
  uint32_t magic;
  uint8_t boot_session_id;
  uint8_t active;
  uint8_t flight_state;
  uint8_t flags;  // bit0=liftoff_confirmed, bit1=alt_zero_valid, bit2=drogue_locked, bit3=mismatch_latched
  float altitude_zero_m;
  uint32_t flight_elapsed_ms;
  uint32_t checksum;
};

RTC_NOINIT_ATTR RawCheckpoint g_rtc_cp;

bool isValidFlightStateByte(uint8_t s) {
  return s <= static_cast<uint8_t>(core::FlightState::kLanded) ||
         s == static_cast<uint8_t>(core::FlightState::kAbort);
}

bool isValidRaw(const RawCheckpoint &raw, uint32_t (*fn)(const uint8_t *, size_t)) {
  if (raw.magic != kCheckpointMagic || raw.active == 0) {
    return false;
  }
  if (!isValidFlightStateByte(raw.flight_state) || !isfinite(raw.altitude_zero_m)) {
    return false;
  }
  const uint32_t expected = fn(reinterpret_cast<const uint8_t *>(&raw),
                               offsetof(RawCheckpoint, checksum));
  return raw.checksum == expected;
}

}  // namespace

FlightCheckpointStore::FlightCheckpointStore(const char *nvs_namespace)
    : nvs_namespace_(nvs_namespace) {}

uint32_t FlightCheckpointStore::computeChecksum(const uint8_t *data, size_t len) {
  uint32_t hash = 2166136261U;
  for (size_t i = 0; i < len; ++i) {
    hash ^= data[i];
    hash *= 16777619U;
  }
  return hash;
}

uint8_t FlightCheckpointStore::allocateNextBootSession() {
  Preferences prefs;
  uint8_t next = 1;
  if (prefs.begin(nvs_namespace_, false)) {
    const uint8_t prev = prefs.getUChar("boot_id", 0);
    next = static_cast<uint8_t>((prev + 1U) & 0x3FU);  // 6-bit (0..63)
    if (next == 0) {
      next = 1;
    }
    prefs.putUChar("boot_id", next);
    prefs.end();
  }
  return next;
}

bool FlightCheckpointStore::loadActive(FlightCheckpointData *out) {
  if (out == nullptr) {
    return false;
  }
  RawCheckpoint raw;
  bool found = false;

  if (isValidRaw(g_rtc_cp, computeChecksum)) {
    raw = g_rtc_cp;
    found = true;
  } else {
    Preferences prefs;
    if (prefs.begin(nvs_namespace_, true)) {
      if (prefs.getBytesLength("cp") == sizeof(RawCheckpoint)) {
        prefs.getBytes("cp", &raw, sizeof(RawCheckpoint));
        if (isValidRaw(raw, computeChecksum)) {
          found = true;
        }
      }
      prefs.end();
    }
  }

  if (!found) {
    return false;
  }
  out->boot_session_id = static_cast<uint8_t>(raw.boot_session_id & 0x3FU);
  out->active = true;
  out->flight_state = static_cast<core::FlightState>(raw.flight_state);
  out->liftoff_confirmed = (raw.flags & 0x01U) != 0U;
  out->altitude_zero_valid = (raw.flags & 0x02U) != 0U;
  out->drogue_locked_out = (raw.flags & 0x04U) != 0U;
  out->mismatch_latched = (raw.flags & 0x08U) != 0U;
  out->takeover_latched = (raw.flags & 0x10U) != 0U;
  out->altitude_zero_m = raw.altitude_zero_m;
  out->flight_elapsed_ms = raw.flight_elapsed_ms;
  return true;
}

void FlightCheckpointStore::saveRtcOnly(const FlightCheckpointData &data) {
  RawCheckpoint raw;
  memset(&raw, 0, sizeof(raw));
  raw.magic = kCheckpointMagic;
  raw.boot_session_id = static_cast<uint8_t>(data.boot_session_id & 0x3FU);
  raw.active = data.active ? 1U : 0U;
  raw.flight_state = static_cast<uint8_t>(data.flight_state);
  raw.flags = static_cast<uint8_t>((data.liftoff_confirmed ? 0x01U : 0U) |
                                   (data.altitude_zero_valid ? 0x02U : 0U) |
                                   (data.drogue_locked_out ? 0x04U : 0U) |
                                   (data.mismatch_latched ? 0x08U : 0U) |
                                   (data.takeover_latched ? 0x10U : 0U));
  raw.altitude_zero_m = data.altitude_zero_m;
  raw.flight_elapsed_ms = data.flight_elapsed_ms;
  raw.checksum = computeChecksum(reinterpret_cast<const uint8_t *>(&raw),
                                 offsetof(RawCheckpoint, checksum));
  g_rtc_cp = raw;
}

void FlightCheckpointStore::flushNvs() {
  if (!isValidRaw(g_rtc_cp, computeChecksum)) {
    return;
  }
  const RawCheckpoint raw = g_rtc_cp;
  Preferences prefs;
  if (prefs.begin(nvs_namespace_, false)) {
    prefs.putBytes("cp", &raw, sizeof(RawCheckpoint));
    prefs.end();
  }
}

void FlightCheckpointStore::save(const FlightCheckpointData &data) {
  saveRtcOnly(data);
  flushNvs();
}

void FlightCheckpointStore::clear() {
  memset(&g_rtc_cp, 0, sizeof(g_rtc_cp));
  Preferences prefs;
  if (prefs.begin(nvs_namespace_, false)) {
    prefs.remove("cp");
    prefs.end();
  }
}

}  // namespace storage
}  // namespace rocket
