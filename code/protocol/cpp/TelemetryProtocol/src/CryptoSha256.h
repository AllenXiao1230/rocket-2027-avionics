#pragma once

#include <stddef.h>
#include <stdint.h>

namespace rocket {
namespace protocol {

// Pure C++17 SHA-256 and HMAC-SHA256 with zero external dependencies.
void sha256(const uint8_t *data, size_t length, uint8_t out_digest[32]);

void hmacSha256(const uint8_t *key,
                size_t key_length,
                const uint8_t *message,
                size_t message_length,
                uint8_t out_mac[32]);

// Constant-time byte comparison to prevent timing side-channels on MAC checks.
bool constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t length);

}  // namespace protocol
}  // namespace rocket
