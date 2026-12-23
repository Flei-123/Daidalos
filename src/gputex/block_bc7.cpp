// BC7 with two of its eight modes: 6 (one ramp of 16 colours, RGBA) for smooth
// blocks and alpha, 1 (two ramps of 8 colours, RGB) where two surfaces meet.
// Layout: Khronos Data Format Specification, "BPTC".
#include "blocks.hpp"

#include "block_bits.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace gputex {

namespace {

const int PIXELS = 16;
const int PARTITIONS = 64;
/* Squared error of a block, all channels: below it mode 6 is as good as it
 * needs to be and the search over the partitions is skipped. */
const float GOOD_ENOUGH = 16.0f;
const int REFINEMENTS = 2;

/* Which pixels of a block belong to the second ramp, bit 0 = first pixel. */
const uint16_t PARTITION[PARTITIONS] = {
    0xCCCC,0x8888,0xEEEE,0xECC8,0xC880,0xFEEC,0xFEC8,0xEC80,0xC800,0xFFEC,0xFE80,0xE800,0xFFE8,0xFF00,0xFFF0,0xF000,
    0xF710,0x008E,0x7100,0x08CE,0x008C,0x7310,0x3100,0x8CCE,0x088C,0x3110,0x6666,0x366C,0x17E8,0x0FF0,0x718E,0x399C,
    0xAAAA,0xF0F0,0x5A5A,0x33CC,0x3C3C,0x55AA,0x9696,0xA55A,0x73CE,0x13C8,0x324C,0x3BDC,0x6996,0xC33C,0x9966,0x0660,
    0x0272,0x04E4,0x4E40,0x2720,0xC936,0x936C,0x39C6,0x639C,0x9336,0x9CC6,0x817E,0xE718,0xCCF0,0x0FCC,0x7744,0xEE22 };
/* The pixel of the second ramp whose index is stored one bit short. */
const uint8_t SECOND_ANCHOR[PARTITIONS] = {
    15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15, 15, 2, 8, 2, 2, 8, 8,15, 2, 8, 2, 2, 8, 8, 2, 2,
    15,15, 6, 8, 2, 8,15,15, 2, 8, 2, 2, 2,15,15, 6,  6, 2, 6, 8,15,15, 2, 2,15,15,15,15,15, 2, 2,15 };

const int WEIGHTS_8[8] = { 0, 9, 18, 27, 37, 46, 55, 64 };
const int WEIGHTS_16[16] = { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 };

struct Mode {
    int channels;
    int end_bits;            /* stored per end and channel, without the p bit */
    bool shared_p;           /* both ends of a ramp share their p bit         */
    int index_count;
    const int *weights;
};
const Mode MODE_1 = { 3, 6, true, 8, WEIGHTS_8 };
const Mode MODE_6 = { 4, 7, false, 16, WEIGHTS_16 };

struct Pixels {
    float v[PIXELS][4];
};

/* One ramp: both ends as stored, their p bits, and an index per pixel. */
struct Ramp {
    int     end[2][4] = {};
    int     p[2] = { 0, 0 };
    uint8_t index[PIXELS] = {};
    float   error = 1e30f;
};

int expanded(const Mode &m, int stored, int p) {
    const int bits = m.end_bits + 1, v = stored << 1 | p;
    return v << (8 - bits) | v >> (2 * bits - 8);
}

int nearest_stored(const Mode &m, float wanted, int p) {
    const int top = (1 << m.end_bits) - 1;
    const int guess = (int)((wanted / 255.0f * (float)(2 * top + 1) - (float)p) * 0.5f + 0.5f);
    int best = 0;
    float best_off = 1e30f;
    for (int s = std::max(0, guess - 1); s <= std::min(top, guess + 1); ++s) {
        const float off = std::fabs((float)expanded(m, s, p) - wanted);
        if (off < best_off) { best_off = off; best = s; }
    }
    return std::min(std::max(best, 0), top);
}

/* Main axis of the pixels in `mask`: a few steps of the power iteration. */
void main_axis(const Pixels &px, uint32_t mask, int channels, float *mean, float *axis) {
    float count = 0, spread[4][4] = {};
    for (int c = 0; c < 4; ++c) mean[c] = 0;
    for (int i = 0; i < PIXELS; ++i) {
        if (!(mask >> i & 1)) continue;
        ++count;
        for (int c = 0; c < channels; ++c) mean[c] += px.v[i][c];
    }
    for (int c = 0; c < channels; ++c) mean[c] /= count;
    for (int i = 0; i < PIXELS; ++i) {
        if (!(mask >> i & 1)) continue;
        for (int a = 0; a < channels; ++a)
            for (int b = 0; b < channels; ++b) spread[a][b] += (px.v[i][a] - mean[a]) * (px.v[i][b] - mean[b]);
    }
    int widest = 0;
    for (int c = 1; c < channels; ++c) if (spread[c][c] > spread[widest][widest]) widest = c;
    for (int c = 0; c < 4; ++c) axis[c] = c < channels ? spread[widest][c] : 0;
    for (int step = 0; step < 6; ++step) {
        float next[4] = {}, largest = 0;
        for (int a = 0; a < channels; ++a) {
            for (int b = 0; b < channels; ++b) next[a] += spread[a][b] * axis[b];
            largest = std::max(largest, std::fabs(next[a]));
        }
        if (largest <= 0) return;
        for (int c = 0; c < channels; ++c) axis[c] = next[c] / largest;
    }
}

/* Fills the indices and the error for ends that are already stored. */
void choose_indices(const Mode &m, const Pixels &px, uint32_t mask, Ramp &ramp) {
    float colour[16][4], direction[4], length = 0;
    int ends[2][4];
    for (int e = 0; e < 2; ++e) for (int c = 0; c < m.channels; ++c) ends[e][c] = expanded(m, ramp.end[e][c], ramp.p[e]);
    for (int k = 0; k < m.index_count; ++k)
        for (int c = 0; c < m.channels; ++c)
            colour[k][c] = (float)(((64 - m.weights[k]) * ends[0][c] + m.weights[k] * ends[1][c] + 32) >> 6);
    for (int c = 0; c < m.channels; ++c) {
        direction[c] = (float)(ends[1][c] - ends[0][c]);
        length += direction[c] * direction[c];
    }
    ramp.error = 0;
    const int top = m.index_count - 1;
    for (int i = 0; i < PIXELS; ++i) {
        if (!(mask >> i & 1)) continue;
        float along = 0;
        for (int c = 0; c < m.channels; ++c) along += (px.v[i][c] - (float)ends[0][c]) * direction[c];
        const int guess = length > 0 ? std::min(std::max((int)(along / length * (float)top + 0.5f), 0), top) : 0;
        float best = 1e30f;
        for (int k = std::max(0, guess - 1); k <= std::min(top, guess + 1); ++k) {
            float error = 0;
            for (int c = 0; c < m.channels; ++c) error += (px.v[i][c] - colour[k][c]) * (px.v[i][c] - colour[k][c]);
            if (error < best) { best = error; ramp.index[i] = (uint8_t)k; }
        }
        ramp.error += best;
    }
}

/* The best p bits for two wanted ends. */
Ramp store_ends(const Mode &m, const Pixels &px, uint32_t mask, const float wanted[2][4]) {
    Ramp best;
    for (int p = 0; p < (m.shared_p ? 2 : 4); ++p) {
        Ramp ramp;
        ramp.p[0] = p & 1;
        ramp.p[1] = m.shared_p ? p & 1 : p >> 1;
        for (int e = 0; e < 2; ++e)
            for (int c = 0; c < m.channels; ++c) ramp.end[e][c] = nearest_stored(m, wanted[e][c], ramp.p[e]);
        choose_indices(m, px, mask, ramp);
        if (ramp.error < best.error) best = ramp;
    }
    return best;
}

/* The ends that fit the chosen indices best, in the least squares sense. */
bool refit_ends(const Mode &m, const Pixels &px, uint32_t mask, const Ramp &ramp, float wanted[2][4]) {
    float aa = 0, ab = 0, bb = 0, ay[4] = {}, by[4] = {};
    for (int i = 0; i < PIXELS; ++i) {
        if (!(mask >> i & 1)) continue;
        const float b = (float)m.weights[ramp.index[i]] / 64.0f, a = 1.0f - b;
        aa += a * a; ab += a * b; bb += b * b;
        for (int c = 0; c < m.channels; ++c) { ay[c] += a * px.v[i][c]; by[c] += b * px.v[i][c]; }
    }
    const float det = aa * bb - ab * ab;
    if (det < 1e-4f) return false;
    for (int c = 0; c < m.channels; ++c) {
        wanted[0][c] = std::min(std::max((bb * ay[c] - ab * by[c]) / det, 0.0f), 255.0f);
        wanted[1][c] = std::min(std::max((aa * by[c] - ab * ay[c]) / det, 0.0f), 255.0f);
    }
    return true;
}

Ramp fit(const Mode &m, const Pixels &px, uint32_t mask) {
    float mean[4], axis[4], lo = 0, hi = 0, length = 0, wanted[2][4];
    main_axis(px, mask, m.channels, mean, axis);
    for (int c = 0; c < m.channels; ++c) length += axis[c] * axis[c];
    for (int i = 0; i < PIXELS && length > 0; ++i) {
        if (!(mask >> i & 1)) continue;
        float along = 0;
        for (int c = 0; c < m.channels; ++c) along += (px.v[i][c] - mean[c]) * axis[c];
        lo = std::min(lo, along / length);
        hi = std::max(hi, along / length);
    }
    for (int c = 0; c < m.channels; ++c) {
        wanted[0][c] = std::min(std::max(mean[c] + axis[c] * lo, 0.0f), 255.0f);
        wanted[1][c] = std::min(std::max(mean[c] + axis[c] * hi, 0.0f), 255.0f);
    }
    Ramp best = store_ends(m, px, mask, wanted);
    for (int i = 0; i < REFINEMENTS && best.error > 0 && refit_ends(m, px, mask, best, wanted); ++i) {
        const Ramp again = store_ends(m, px, mask, wanted);
        if (again.error >= best.error) break;
        best = again;
    }
    return best;
}

/* What is left of the pixels' spread once a ramp follows their main axis. */
struct Moments {
    float count = 0, sum[3] = {}, square[6] = {};    /* xx yy zz xy xz yz */

    void add(const float *v) {
        ++count;
        for (int c = 0; c < 3; ++c) { sum[c] += v[c]; square[c] += v[c] * v[c]; }
        square[3] += v[0] * v[1]; square[4] += v[0] * v[2]; square[5] += v[1] * v[2];
    }
    Moments without(const Moments &o) const {
        Moments r = *this;
        r.count -= o.count;
        for (int c = 0; c < 3; ++c) r.sum[c] -= o.sum[c];
        for (int i = 0; i < 6; ++i) r.square[i] -= o.square[i];
        return r;
    }
    float off_axis() const {
        const float xx = square[0] - sum[0] * sum[0] / count, yy = square[1] - sum[1] * sum[1] / count;
        const float zz = square[2] - sum[2] * sum[2] / count, xy = square[3] - sum[0] * sum[1] / count;
        const float xz = square[4] - sum[0] * sum[2] / count, yz = square[5] - sum[1] * sum[2] / count;
        float x = xx + xy + xz, y = xy + yy + yz, z = xz + yz + zz;
        if (x * x + y * y + z * z < 1e-3f) { x = xx - xy; y = xy - yy; z = xz - yz; }
        for (int i = 0; i < 3; ++i) {
            const float nx = xx * x + xy * y + xz * z, ny = xy * x + yy * y + yz * z, nz = xz * x + yz * y + zz * z;
            const float largest = std::max({ std::fabs(nx), std::fabs(ny), std::fabs(nz) });
            if (largest <= 0) return xx + yy + zz;
            x = nx / largest; y = ny / largest; z = nz / largest;
        }
        const float along = (xx * x * x + yy * y * y + zz * z * z + 2 * (xy * x * y + xz * x * z + yz * y * z)) /
                            (x * x + y * y + z * z);
        return xx + yy + zz - along;
    }
};

/* The partition whose two halves are each closest to a straight ramp. */
int best_partition(const Pixels &px) {
    Moments all;
    for (int i = 0; i < PIXELS; ++i) all.add(px.v[i]);
    int best = 0;
    float least = 1e30f;
    for (int k = 0; k < PARTITIONS; ++k) {
        Moments second;
        for (int i = 0; i < PIXELS; ++i) if (PARTITION[k] >> i & 1) second.add(px.v[i]);
        const float left = second.off_axis() + all.without(second).off_axis();
        if (left < least) { least = left; best = k; }
    }
    return best;
}

/* An anchor's index has no top bit, so it has to lie in the lower half. */
void anchor_low(const Mode &m, int anchor, Ramp &ramp) {
    if (ramp.index[anchor] < m.index_count / 2) return;
    std::swap(ramp.end[0], ramp.end[1]);
    std::swap(ramp.p[0], ramp.p[1]);
    for (uint8_t &i : ramp.index) i = (uint8_t)(m.index_count - 1 - i);
}

void write_mode_6(Ramp ramp, uint8_t *out) {
    anchor_low(MODE_6, 0, ramp);
    BlockBits bits(out);
    bits.put(1u << 6, 7);
    for (int c = 0; c < 4; ++c) for (int e = 0; e < 2; ++e) bits.put((uint32_t)ramp.end[e][c], 7);
    bits.put((uint32_t)ramp.p[0], 1);
    bits.put((uint32_t)ramp.p[1], 1);
    for (int i = 0; i < PIXELS; ++i) bits.put(ramp.index[i], i ? 4 : 3);
}

void write_mode_1(int partition, Ramp first, Ramp second, uint8_t *out) {
    const int anchor = SECOND_ANCHOR[partition];
    anchor_low(MODE_1, 0, first);
    anchor_low(MODE_1, anchor, second);
    const Ramp *const ramps[2] = { &first, &second };
    BlockBits bits(out);
    bits.put(1u << 1, 2);
    bits.put((uint32_t)partition, 6);
    for (int c = 0; c < 3; ++c)
        for (const Ramp *r : ramps) for (int e = 0; e < 2; ++e) bits.put((uint32_t)r->end[e][c], 6);
    for (const Ramp *r : ramps) bits.put((uint32_t)r->p[0], 1);
    for (int i = 0; i < PIXELS; ++i)
        bits.put(ramps[PARTITION[partition] >> i & 1]->index[i], i == 0 || i == anchor ? 2 : 3);
}

} // namespace

void encode_bc7(const uint8_t *rgba, uint8_t *out) {
    Pixels px;
    bool opaque = true;
    for (int i = 0; i < PIXELS; ++i) {
        for (int c = 0; c < 4; ++c) px.v[i][c] = rgba[i * 4 + c];
        opaque = opaque && rgba[i * 4 + 3] == 255;
    }
    const Ramp whole = fit(MODE_6, px, 0xFFFF);
    if (opaque && whole.error > GOOD_ENOUGH) {
        const int partition = best_partition(px);
        const uint32_t mask = PARTITION[partition];
        const Ramp first = fit(MODE_1, px, ~mask & 0xFFFF), second = fit(MODE_1, px, mask);
        if (first.error + second.error < whole.error) return write_mode_1(partition, first, second, out);
    }
    write_mode_6(whole, out);
}

} // namespace gputex
