#include "blocks.hpp"

#include "block_bits.hpp"

#include <cmath>

namespace gputex {

namespace {

/* One channel into every fourth byte. */
void decode_channel(const uint8_t *block, uint8_t *out) {
    const int a = block[0], b = block[1];
    BlockReader in(block + 2);
    for (int i = 0; i < 16; ++i) {
        const int k = in.take(3);
        int v = k ? b : a;
        if (k > 1 && a > b) v = ((8 - k) * a + (k - 1) * b + 3) / 7;
        else if (k > 1) v = k == 6 ? 0 : k == 7 ? 255 : ((6 - k) * a + (k - 1) * b + 2) / 5;
        out[i * 4] = (uint8_t)v;
    }
}

/* The third part of a direction whose first two are stored. */
uint8_t outward(uint8_t x, uint8_t y) {
    const float a = (float)x / 127.5f - 1.0f, b = (float)y / 127.5f - 1.0f, rest = 1.0f - a * a - b * b;
    return (uint8_t)((rest > 0.0f ? std::sqrt(rest) : 0.0f) * 127.5f + 128.0f);
}

} // namespace

void decode_bc5(const uint8_t *block, uint8_t *rgba) {
    decode_channel(block, rgba);
    decode_channel(block + 8, rgba + 1);
    for (int i = 0; i < 16; ++i) {
        rgba[i * 4 + 2] = outward(rgba[i * 4], rgba[i * 4 + 1]);
        rgba[i * 4 + 3] = 255;
    }
}

} // namespace gputex
