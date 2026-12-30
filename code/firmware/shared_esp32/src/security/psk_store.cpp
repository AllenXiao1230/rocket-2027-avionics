#include "security/psk_store.h"

#include <Preferences.h>
#include <string.h>

namespace rocket {
namespace storage {

namespace {

constexpr const char *kNvsNamespace = "rk27_sec";
constexpr const char *kNvsKeyPsk = "cmd_psk";
constexpr size_t kMinPskLen = 16;
constexpr size_t kMaxPskLen = 32;

#if defined(BUILD_SAFETY_FLIGHT_LIVE) && defined(FLIGHT_PSK_HEX)
int hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
  if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
  return -1;
}

size_t parseHexPsk(const char *hex, uint8_t out[kMaxPskLen]) {
  if (hex == nullptr) {
    return 0;
  }
  const size_t slen = strlen(hex);
  if ((slen % 2) != 0) {
    return 0;
  }
  const size_t nbytes = slen / 2;
  if (nbytes < kMinPskLen || nbytes > kMaxPskLen) {
    return 0;
  }
  for (size_t i = 0; i < nbytes; ++i) {
    const int hi = hexNibble(hex[i * 2]);
    const int lo = hexNibble(hex[i * 2 + 1]);
    if (hi < 0 || lo < 0) {
      memset(out, 0, kMaxPskLen);
      return 0;
    }
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return nbytes;
}
#endif

}  // namespace

size_t loadCommandPsk(uint8_t out_psk[32],
                      const uint8_t *bench_fallback,
                      size_t bench_len,
                      bool *used_nvs_key) {
  if (used_nvs_key != nullptr) {
    *used_nvs_key = false;
  }
  if (out_psk == nullptr) {
    return 0;
  }
  memset(out_psk, 0, kMaxPskLen);

  Preferences prefs;
  if (prefs.begin(kNvsNamespace, true)) {
    const size_t nvs_len = prefs.getBytesLength(kNvsKeyPsk);
    if (nvs_len >= kMinPskLen && nvs_len <= kMaxPskLen) {
      const size_t got = prefs.getBytes(kNvsKeyPsk, out_psk, nvs_len);
      prefs.end();
      if (got == nvs_len) {
        if (used_nvs_key != nullptr) {
          *used_nvs_key = true;
        }
        return nvs_len;
      }
      memset(out_psk, 0, kMaxPskLen);
    } else {
      prefs.end();
    }
  }

#if defined(BUILD_SAFETY_FLIGHT_LIVE)
#if defined(FLIGHT_PSK_HEX)
  return parseHexPsk(FLIGHT_PSK_HEX, out_psk);
#else
  (void)bench_fallback;
  (void)bench_len;
  // Fail-closed: rev2_flight_live MUST NOT fall back to the public bench PSK.
  return 0;
#endif
#else
  if (bench_fallback != nullptr && bench_len >= kMinPskLen) {
    const size_t copy_len = bench_len <= kMaxPskLen ? bench_len : kMaxPskLen;
    memcpy(out_psk, bench_fallback, copy_len);
    return copy_len;
  }
  return 0;
#endif
}

}  // namespace storage
}  // namespace rocket
