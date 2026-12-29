#include "CryptoSha256.h"

#include <string.h>

namespace rocket {
namespace protocol {
namespace {

constexpr uint32_t kSha256K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u,
};

inline uint32_t rotr32(uint32_t value, uint32_t bits) {
  return (value >> bits) | (value << (32u - bits));
}

struct Sha256Ctx {
  uint32_t state[8];
  uint64_t bit_count;
  uint8_t buffer[64];
  size_t buffer_len;
};

void sha256Transform(uint32_t state[8], const uint8_t block[64]) {
  uint32_t w[64];
  for (size_t i = 0; i < 16; ++i) {
    w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
           (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
           (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
           static_cast<uint32_t>(block[i * 4 + 3]);
  }
  for (size_t i = 16; i < 64; ++i) {
    const uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
    const uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }

  uint32_t a = state[0];
  uint32_t b = state[1];
  uint32_t c = state[2];
  uint32_t d = state[3];
  uint32_t e = state[4];
  uint32_t f = state[5];
  uint32_t g = state[6];
  uint32_t h = state[7];

  for (size_t i = 0; i < 64; ++i) {
    const uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
    const uint32_t ch = (e & f) ^ ((~e) & g);
    const uint32_t temp1 = h + s1 + ch + kSha256K[i] + w[i];
    const uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
    const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
    const uint32_t temp2 = s0 + maj;

    h = g;
    g = f;
    f = e;
    e = d + temp1;
    d = c;
    c = b;
    b = a;
    a = temp1 + temp2;
  }

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
  state[5] += f;
  state[6] += g;
  state[7] += h;
}

void sha256Init(Sha256Ctx &ctx) {
  ctx.state[0] = 0x6a09e667u;
  ctx.state[1] = 0xbb67ae85u;
  ctx.state[2] = 0x3c6ef372u;
  ctx.state[3] = 0xa54ff53au;
  ctx.state[4] = 0x510e527fu;
  ctx.state[5] = 0x9b05688cu;
  ctx.state[6] = 0x1f83d9abu;
  ctx.state[7] = 0x5be0cd19u;
  ctx.bit_count = 0;
  ctx.buffer_len = 0;
}

void sha256Update(Sha256Ctx &ctx, const uint8_t *data, size_t length) {
  if (data == nullptr || length == 0) {
    return;
  }
  ctx.bit_count += static_cast<uint64_t>(length) * 8u;
  size_t offset = 0;
  if (ctx.buffer_len > 0) {
    const size_t space = 64u - ctx.buffer_len;
    const size_t take = length < space ? length : space;
    memcpy(ctx.buffer + ctx.buffer_len, data, take);
    ctx.buffer_len += take;
    offset += take;
    if (ctx.buffer_len == 64u) {
      sha256Transform(ctx.state, ctx.buffer);
      ctx.buffer_len = 0;
    }
  }
  while (offset + 64u <= length) {
    sha256Transform(ctx.state, data + offset);
    offset += 64u;
  }
  if (offset < length) {
    ctx.buffer_len = length - offset;
    memcpy(ctx.buffer, data + offset, ctx.buffer_len);
  }
}

void sha256Final(Sha256Ctx &ctx, uint8_t out_digest[32]) {
  ctx.buffer[ctx.buffer_len++] = 0x80u;
  if (ctx.buffer_len > 56u) {
    while (ctx.buffer_len < 64u) {
      ctx.buffer[ctx.buffer_len++] = 0x00u;
    }
    sha256Transform(ctx.state, ctx.buffer);
    ctx.buffer_len = 0;
  }
  while (ctx.buffer_len < 56u) {
    ctx.buffer[ctx.buffer_len++] = 0x00u;
  }
  for (int i = 7; i >= 0; --i) {
    ctx.buffer[ctx.buffer_len++] = static_cast<uint8_t>((ctx.bit_count >> (i * 8)) & 0xFFu);
  }
  sha256Transform(ctx.state, ctx.buffer);

  for (size_t i = 0; i < 8; ++i) {
    out_digest[i * 4] = static_cast<uint8_t>((ctx.state[i] >> 24) & 0xFFu);
    out_digest[i * 4 + 1] = static_cast<uint8_t>((ctx.state[i] >> 16) & 0xFFu);
    out_digest[i * 4 + 2] = static_cast<uint8_t>((ctx.state[i] >> 8) & 0xFFu);
    out_digest[i * 4 + 3] = static_cast<uint8_t>(ctx.state[i] & 0xFFu);
  }
}

}  // namespace

void sha256(const uint8_t *data, size_t length, uint8_t out_digest[32]) {
  Sha256Ctx ctx;
  sha256Init(ctx);
  sha256Update(ctx, data, length);
  sha256Final(ctx, out_digest);
}

void hmacSha256(const uint8_t *key,
                size_t key_length,
                const uint8_t *message,
                size_t message_length,
                uint8_t out_mac[32]) {
  uint8_t key_block[64];
  memset(key_block, 0, sizeof(key_block));
  if (key != nullptr && key_length > 64u) {
    sha256(key, key_length, key_block);
  } else if (key != nullptr && key_length > 0) {
    memcpy(key_block, key, key_length);
  }

  uint8_t ipad[64];
  uint8_t opad[64];
  for (size_t i = 0; i < 64u; ++i) {
    ipad[i] = static_cast<uint8_t>(key_block[i] ^ 0x36u);
    opad[i] = static_cast<uint8_t>(key_block[i] ^ 0x5Cu);
  }

  uint8_t inner_digest[32];
  Sha256Ctx inner;
  sha256Init(inner);
  sha256Update(inner, ipad, sizeof(ipad));
  sha256Update(inner, message, message_length);
  sha256Final(inner, inner_digest);

  Sha256Ctx outer;
  sha256Init(outer);
  sha256Update(outer, opad, sizeof(opad));
  sha256Update(outer, inner_digest, sizeof(inner_digest));
  sha256Final(outer, out_mac);
}

bool constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t length) {
  if (a == nullptr || b == nullptr) {
    return false;
  }
  uint8_t diff = 0;
  for (size_t i = 0; i < length; ++i) {
    diff |= static_cast<uint8_t>(a[i] ^ b[i]);
  }
  return diff == 0;
}

}  // namespace protocol
}  // namespace rocket
