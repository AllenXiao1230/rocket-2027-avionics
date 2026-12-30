#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace storage {

// Loads Command v3 HMAC-SHA256 PSK (16..32 bytes).
// Resolution order:
//   1. NVS namespace "rk27_sec", key "cmd_psk" (16..32 raw bytes).
//   2. Under BUILD_SAFETY_FLIGHT_LIVE: optional compile-time hex macro FLIGHT_PSK_HEX;
//      if absent or invalid, returns 0 (FAIL-CLOSED — NEVER uses bench_fallback).
//   3. Under ObserveOnly / GroundTest: copies bench_fallback (16..32 bytes).
size_t loadCommandPsk(uint8_t out_psk[32],
                      const uint8_t *bench_fallback,
                      size_t bench_len,
                      bool *used_nvs_key = nullptr);

}  // namespace storage
}  // namespace rocket
