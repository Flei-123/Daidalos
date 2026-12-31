// BC7 with two of its eight modes: 6 (one ramp of 16 colours, RGBA) for smooth
// blocks and alpha, 1 (two ramps of 8 colours, RGB) where two surfaces meet.
// Layout: Khronos Data Format Specification, "BPTC".
#include "blocks.hpp"

#include "bc7_ramp.hpp"
#include "bc7_tables.hpp"
#include "block_bits.hpp"

#include <algorithm>
#include <cstring>

namespace gputex {

namespace {

/* Squared error of a block, all channels: below it (45 dB) mode 6 is as good as
 * it needs to be and the search over the partitions is skipped. */
const int GOOD_ENOUGH = 128;

const PixelMask ALL = { { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 } };

/* An anchor's index has no top bit, so it has to lie in the lower half. */
void anchor_low(int anchor, int steps, Ramp &ramp) {
    if (ramp.index[anchor] < steps / 2) return;
    std::swap(ramp.end[0], ramp.end[1]);
    std::swap(ramp.p[0], ramp.p[1]);
    for (int &i : ramp.index) i = steps - 1 - i;
}

void write_mode_6(Ramp ramp, uint8_t *out) {
    anchor_low(0, 16, ramp);
    BlockBits bits(out);
    bits.put(1u << 6, 7);
    for (int c = 0; c < 4; ++c) for (int e = 0; e < 2; ++e) bits.put((uint32_t)ramp.end[e][c], 7);
    bits.put((uint32_t)ramp.p[0], 1);
    bits.put((uint32_t)ramp.p[1], 1);
    for (int i = 0; i < BLOCK_PIXELS; ++i) bits.put((uint32_t)ramp.index[i], i ? 4 : 3);
}

void write_mode_1(int partition, Ramp first, Ramp second, uint8_t *out) {
    const int anchor = BC7_HALVES_ANCHOR[partition];
    anchor_low(0, 8, first);
    anchor_low(anchor, 8, second);
    const Ramp *const ramps[2] = { &first, &second };
    BlockBits bits(out);
    bits.put(1u << 1, 2);
    bits.put((uint32_t)partition, 6);
    for (int c = 0; c < 3; ++c)
        for (const Ramp *r : ramps) for (int e = 0; e < 2; ++e) bits.put((uint32_t)r->end[e][c], 6);
    for (const Ramp *r : ramps) bits.put((uint32_t)r->p[0], 1);
    for (int i = 0; i < BLOCK_PIXELS; ++i)
        bits.put((uint32_t)ramps[BC7_HALVES[partition] >> i & 1]->index[i], i == 0 || i == anchor ? 2 : 3);
}

} // namespace

void encode_bc7(const uint8_t *rgba, uint8_t *out) {
    BlockPixels px;
    uint32_t pixel[BLOCK_PIXELS], alpha = 255;
    std::memcpy(pixel, rgba, sizeof(pixel));
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < BLOCK_PIXELS; ++i) px.v[c][i] = (int)(pixel[i] >> (8 * c) & 255);
    for (uint32_t v : pixel) alpha &= v >> 24;
    const Ramp whole = fit_ramp_rgba(px, ALL);
    if (alpha == 255 && whole.error > GOOD_ENOUGH) {
        const int partition = best_partition(px);
        const Ramp first = fit_ramp_rgb(px, half_mask(partition, 0)), second = fit_ramp_rgb(px, half_mask(partition, 1));
        if (first.error + second.error < whole.error) return write_mode_1(partition, first, second, out);
    }
    write_mode_6(whole, out);
}

} // namespace gputex
