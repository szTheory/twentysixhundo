#include "internal/twx_internal.h"

#include <string.h>

/* SHA-256 from NIST FIPS 180-4, Secure Hash Standard:
 * https://csrc.nist.gov/pubs/fips/180-4/upd1/final */
static const uint32_t round_constants[64] = {
    UINT32_C(0x428a2f98), UINT32_C(0x71374491), UINT32_C(0xb5c0fbcf),
    UINT32_C(0xe9b5dba5), UINT32_C(0x3956c25b), UINT32_C(0x59f111f1),
    UINT32_C(0x923f82a4), UINT32_C(0xab1c5ed5), UINT32_C(0xd807aa98),
    UINT32_C(0x12835b01), UINT32_C(0x243185be), UINT32_C(0x550c7dc3),
    UINT32_C(0x72be5d74), UINT32_C(0x80deb1fe), UINT32_C(0x9bdc06a7),
    UINT32_C(0xc19bf174), UINT32_C(0xe49b69c1), UINT32_C(0xefbe4786),
    UINT32_C(0x0fc19dc6), UINT32_C(0x240ca1cc), UINT32_C(0x2de92c6f),
    UINT32_C(0x4a7484aa), UINT32_C(0x5cb0a9dc), UINT32_C(0x76f988da),
    UINT32_C(0x983e5152), UINT32_C(0xa831c66d), UINT32_C(0xb00327c8),
    UINT32_C(0xbf597fc7), UINT32_C(0xc6e00bf3), UINT32_C(0xd5a79147),
    UINT32_C(0x06ca6351), UINT32_C(0x14292967), UINT32_C(0x27b70a85),
    UINT32_C(0x2e1b2138), UINT32_C(0x4d2c6dfc), UINT32_C(0x53380d13),
    UINT32_C(0x650a7354), UINT32_C(0x766a0abb), UINT32_C(0x81c2c92e),
    UINT32_C(0x92722c85), UINT32_C(0xa2bfe8a1), UINT32_C(0xa81a664b),
    UINT32_C(0xc24b8b70), UINT32_C(0xc76c51a3), UINT32_C(0xd192e819),
    UINT32_C(0xd6990624), UINT32_C(0xf40e3585), UINT32_C(0x106aa070),
    UINT32_C(0x19a4c116), UINT32_C(0x1e376c08), UINT32_C(0x2748774c),
    UINT32_C(0x34b0bcb5), UINT32_C(0x391c0cb3), UINT32_C(0x4ed8aa4a),
    UINT32_C(0x5b9cca4f), UINT32_C(0x682e6ff3), UINT32_C(0x748f82ee),
    UINT32_C(0x78a5636f), UINT32_C(0x84c87814), UINT32_C(0x8cc70208),
    UINT32_C(0x90befffa), UINT32_C(0xa4506ceb), UINT32_C(0xbef9a3f7),
    UINT32_C(0xc67178f2)};

static uint32_t rotate_right(uint32_t value, unsigned int amount)
{
    return (value >> amount) | (value << (32u - amount));
}

static uint32_t load_be32(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24u) | ((uint32_t)bytes[1] << 16u) |
           ((uint32_t)bytes[2] << 8u) | (uint32_t)bytes[3];
}

static void store_be32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)(value >> 24u);
    bytes[1] = (uint8_t)(value >> 16u);
    bytes[2] = (uint8_t)(value >> 8u);
    bytes[3] = (uint8_t)value;
}

static void compress(uint32_t state[8], const uint8_t block[64])
{
    uint32_t words[64];
    uint32_t a = state[0];
    uint32_t b = state[1];
    uint32_t c = state[2];
    uint32_t d = state[3];
    uint32_t e = state[4];
    uint32_t f = state[5];
    uint32_t g = state[6];
    uint32_t h = state[7];
    size_t i;

    for (i = 0u; i < 16u; ++i) {
        words[i] = load_be32(block + (i * 4u));
    }
    for (i = 16u; i < 64u; ++i) {
        const uint32_t x = words[i - 15u];
        const uint32_t y = words[i - 2u];
        const uint32_t sigma0 = rotate_right(x, 7u) ^ rotate_right(x, 18u) ^
                                (x >> 3u);
        const uint32_t sigma1 = rotate_right(y, 17u) ^ rotate_right(y, 19u) ^
                                (y >> 10u);

        words[i] = words[i - 16u] + sigma0 + words[i - 7u] + sigma1;
    }

    for (i = 0u; i < 64u; ++i) {
        const uint32_t sum1 = rotate_right(e, 6u) ^ rotate_right(e, 11u) ^
                              rotate_right(e, 25u);
        const uint32_t choose = (e & f) ^ (~e & g);
        const uint32_t temp1 = h + sum1 + choose + round_constants[i] +
                               words[i];
        const uint32_t sum0 = rotate_right(a, 2u) ^ rotate_right(a, 13u) ^
                              rotate_right(a, 22u);
        const uint32_t majority = (a & b) ^ (a & c) ^ (b & c);
        const uint32_t temp2 = sum0 + majority;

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

void twx_sha256(const uint8_t *bytes, size_t size, uint8_t digest[32])
{
    uint32_t state[8] = {UINT32_C(0x6a09e667), UINT32_C(0xbb67ae85),
                         UINT32_C(0x3c6ef372), UINT32_C(0xa54ff53a),
                         UINT32_C(0x510e527f), UINT32_C(0x9b05688c),
                         UINT32_C(0x1f83d9ab), UINT32_C(0x5be0cd19)};
    uint8_t final_blocks[128] = {0u};
    const size_t complete_size = size - (size % 64u);
    const size_t tail_size = size % 64u;
    const size_t final_size = tail_size < 56u ? 64u : 128u;
    const uint64_t bit_length = (uint64_t)size * UINT64_C(8);
    size_t offset;
    size_t i;

    if (digest == NULL || (bytes == NULL && size != 0u)) {
        return;
    }

    for (offset = 0u; offset < complete_size; offset += 64u) {
        compress(state, bytes + offset);
    }

    if (tail_size != 0u) {
        memcpy(final_blocks, bytes + complete_size, tail_size);
    }
    final_blocks[tail_size] = 0x80u;
    for (i = 0u; i < 8u; ++i) {
        final_blocks[final_size - 1u - i] =
            (uint8_t)(bit_length >> (i * 8u));
    }
    compress(state, final_blocks);
    if (final_size == 128u) {
        compress(state, final_blocks + 64u);
    }

    for (i = 0u; i < 8u; ++i) {
        store_be32(digest + (i * 4u), state[i]);
    }
}
