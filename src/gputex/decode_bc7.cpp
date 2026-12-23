// All eight BC7 modes: files from other tools use every one of them.
#include "blocks.hpp"

#include "bc7_tables.hpp"
#include "block_bits.hpp"

#include <algorithm>
#include <cstring>

namespace gputex {

namespace {

/* Bits of each part of a block, in the order they are stored. */
struct Mode {
    int ramps, partition, rotation, selector, colour, alpha;
    int own_low_bits;             /* 1: a lowest bit per end */
    int shared_low_bits;          /* 1: a lowest bit per ramp */
    int index, second_index;
};

const Mode MODES[8] = {
    { 3, 4, 0, 0, 4, 0, 1, 0, 3, 0 },
    { 2, 6, 0, 0, 6, 0, 0, 1, 3, 0 },
    { 3, 6, 0, 0, 5, 0, 0, 0, 2, 0 },
    { 2, 6, 0, 0, 7, 0, 1, 0, 2, 0 },
    { 1, 0, 2, 1, 5, 6, 0, 0, 2, 3 },
    { 1, 0, 2, 0, 7, 8, 0, 0, 2, 2 },
    { 1, 0, 0, 0, 7, 7, 1, 0, 4, 0 },
    { 2, 6, 0, 0, 5, 5, 1, 0, 2, 0 },
};

struct Ends { int v[6][4]; };     /* ramp * 2 + end, channel; 0..255 */

int ramp_of(const Mode &m, int partition, int pixel) {
    if (m.ramps == 1) return 0;
    if (m.ramps == 2) return BC7_HALVES[partition] >> pixel & 1;
    return (int)(BC7_THIRDS[partition] >> (pixel * 2) & 3);
}

/* The first index of every ramp is stored one bit short. */
bool is_anchor(const Mode &m, int partition, int pixel) {
    if (pixel == 0) return true;
    if (m.ramps == 2) return pixel == BC7_HALVES_ANCHOR[partition];
    return m.ramps == 3 && (pixel == BC7_THIRDS_ANCHOR[0][partition] || pixel == BC7_THIRDS_ANCHOR[1][partition]);
}

int to_byte(int v, int bits) {
    v <<= 8 - bits;
    return v | v >> bits;
}

Ends read_ends(const Mode &m, BlockReader &in) {
    Ends ends;
    const int count = m.ramps * 2;
    for (int c = 0; c < 4; ++c)
        for (int e = 0; e < count; ++e) ends.v[e][c] = in.take(c < 3 ? m.colour : m.alpha);
    int low[6] = {};
    for (int e = 0; e < count && m.own_low_bits; ++e) low[e] = in.take(1);
    for (int e = 0; e < count && m.shared_low_bits; e += 2) low[e] = low[e + 1] = in.take(1);
    const int extra = m.own_low_bits | m.shared_low_bits;
    for (int e = 0; e < count; ++e)
        for (int c = 0; c < 4; ++c)
            ends.v[e][c] = c == 3 && !m.alpha ? 255
                         : to_byte(ends.v[e][c] << extra | (extra ? low[e] : 0), (c < 3 ? m.colour : m.alpha) + extra);
    return ends;
}

int mixed(int a, int b, int index, int bits) {
    const int w = bits == 2 ? BC7_WEIGHTS_2[index] : bits == 3 ? BC7_WEIGHTS_3[index] : BC7_WEIGHTS_4[index];
    return ((64 - w) * a + w * b + 32) >> 6;
}

} // namespace

void decode_bc7(const uint8_t *block, uint8_t *rgba) {
    int mode = 0;
    while (mode < 8 && !(block[0] >> mode & 1)) ++mode;
    if (mode == 8) {              /* reserved: transparent black */
        std::memset(rgba, 0, 64);
        return;
    }
    const Mode &m = MODES[mode];
    BlockReader in(block);
    in.take(mode + 1);
    const int partition = in.take(m.partition), rotation = in.take(m.rotation), selector = in.take(m.selector);
    const Ends ends = read_ends(m, in);
    int index[16], second[16];
    for (int i = 0; i < 16; ++i) index[i] = in.take(m.index - is_anchor(m, partition, i));
    for (int i = 0; i < 16; ++i) second[i] = m.second_index ? in.take(m.second_index - (i == 0)) : index[i];
    int colour_bits = m.index, alpha_bits = m.second_index ? m.second_index : m.index;
    if (selector) std::swap(colour_bits, alpha_bits);
    for (int i = 0; i < 16; ++i) {
        const int *a = ends.v[ramp_of(m, partition, i) * 2], *b = a + 4;
        const int colour = selector ? second[i] : index[i], alpha = selector ? index[i] : second[i];
        uint8_t *out = rgba + i * 4;
        for (int c = 0; c < 3; ++c) out[c] = (uint8_t)mixed(a[c], b[c], colour, colour_bits);
        out[3] = (uint8_t)mixed(a[3], b[3], alpha, alpha_bits);
        if (rotation) std::swap(out[3], out[rotation - 1]);
    }
}

} // namespace gputex
