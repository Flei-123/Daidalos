#include "bc7_ramp.hpp"

#include <algorithm>
#include <cmath>

namespace gputex {

namespace {

const int AXIS_STEPS = 4;
const int FINE = 32;                    /* squared error of a block (51 dB) that nobody sees: no second try */
const int AXIS_SCALE = 1024;            /* the axis in whole numbers */

/* The spec's weights without a table: (k * 64 + ROUND) / TOP, the division as a multiplication. */
struct Rgba {
    static const int CHANNELS = 4, END_BITS = 7, TOP = 15, ROUND = 7, INVERSE = 4370;
    static const bool SHARED_P = false;
};
struct Rgb {
    static const int CHANNELS = 3, END_BITS = 6, TOP = 7, ROUND = 3, INVERSE = 9363;
    static const bool SHARED_P = true;
};

template <class M> int weight(int k) { return ((k * 64 + M::ROUND) * M::INVERSE) >> 16; }

template <class M> int expanded(int stored, int p) {
    const int bits = M::END_BITS + 1, v = stored << 1 | p;
    return v << (8 - bits) | v >> (2 * bits - 8);
}

template <class M> int nearest_stored(float wanted, int p) {
    const int top = (1 << M::END_BITS) - 1;
    const int nearest = (int)((wanted / 255.0f * (float)(2 * top + 1) - (float)p) * 0.5f + 0.5f);
    return std::min(std::max(nearest, 0), top);
}

/* Main axis of the pixels: a few steps of the power iteration. False if they are all alike. */
template <class M> bool main_axis(const BlockPixels &px, const PixelMask &mask, float *mean, int *axis) {
    const int count = -total([&](int i) { return mask.in[i]; });
    int sum[4] = {};
    for (int c = 0; c < M::CHANNELS; ++c) {
        sum[c] = total([&](int i) { return px.v[c][i] & mask.in[i]; });
        mean[c] = (float)sum[c] / (float)count;
    }
    float spread[4][4] = {}, at[4] = {};
    for (int a = 0; a < M::CHANNELS; ++a)
        for (int b = a; b < M::CHANNELS; ++b) {
            const int products = total([&](int i) { return (px.v[a][i] * px.v[b][i]) & mask.in[i]; });
            spread[a][b] = spread[b][a] = (float)(products * count - sum[a] * sum[b]);
        }
    int widest = 0;
    for (int c = 1; c < M::CHANNELS; ++c) if (spread[c][c] > spread[widest][widest]) widest = c;
    if (spread[widest][widest] <= 0) return false;
    for (int c = 0; c < 4; ++c) at[c] = spread[widest][c] / spread[widest][widest];
    for (int step = 0; step < AXIS_STEPS; ++step) {
        float next[4] = {}, largest = 1e-20f;
        for (int a = 0; a < 4; ++a) {
            next[a] = spread[a][0] * at[0] + spread[a][1] * at[1] + spread[a][2] * at[2] + spread[a][3] * at[3];
            largest = std::max(largest, std::fabs(next[a]));
        }
        for (int c = 0; c < 4; ++c) at[c] = next[c] / largest;
    }
    for (int c = 0; c < 4; ++c) axis[c] = (int)std::lround(at[c] * (float)AXIS_SCALE);
    return true;
}

/* Fills the indices and the error for ends that are already stored. */
template <class M> void choose_indices(const BlockPixels &px, const PixelMask &mask, Ramp &ramp) {
    int from[4] = {}, way[4] = {}, length = 0;
    for (int c = 0; c < M::CHANNELS; ++c) {
        from[c] = expanded<M>(ramp.end[0][c], ramp.p[0]);
        way[c] = expanded<M>(ramp.end[1][c], ramp.p[1]) - from[c];
        length += way[c] * way[c];
    }
    const float scale = length ? (float)M::TOP / (float)length : 0;
    int along[BLOCK_PIXELS] = {}, share[BLOCK_PIXELS], error = 0;
    for (int c = 0; c < M::CHANNELS; ++c) each([&](int i) { along[i] += (px.v[c][i] - from[c]) * way[c]; });
    each([&](int i) {
        const int before = along[i] > 0 ? along[i] : 0, k = (int)((float)before * scale + 0.5f);
        ramp.index[i] = k < M::TOP ? k : (int)M::TOP;
        share[i] = weight<M>(ramp.index[i]);
    });
    for (int c = 0; c < M::CHANNELS; ++c)
        error += total([&](int i) {
            const int off = from[c] + ((share[i] * way[c] + 32) >> 6) - px.v[c][i];
            return (off * off) & mask.in[i];
        });
    ramp.error = error;
}

/* How far an end lands from what is wanted; `stored` gets it. */
template <class M> float store_end(const float *wanted, int p, int *stored) {
    float off = 0;
    for (int c = 0; c < M::CHANNELS; ++c) {
        stored[c] = nearest_stored<M>(wanted[c], p);
        const float d = (float)expanded<M>(stored[c], p) - wanted[c];
        off += d * d;
    }
    return off;
}

/* Two wanted ends with the p bits that hit them best. Trying every pair of bits
 * on the pixels gains a tenth of a decibel for several times the work. */
template <class M> Ramp store_ends(const BlockPixels &px, const PixelMask &mask, const float wanted[2][4]) {
    int stored[2][2][4] = {};           /* p, end, channel */
    float off[2][2];
    for (int p = 0; p < 2; ++p) for (int e = 0; e < 2; ++e) off[p][e] = store_end<M>(wanted[e], p, stored[p][e]);
    Ramp ramp;
    const int together = off[1][0] + off[1][1] < off[0][0] + off[0][1];
    for (int e = 0; e < 2; ++e) {
        ramp.p[e] = M::SHARED_P ? together : off[1][e] < off[0][e];
        std::copy(stored[ramp.p[e]][e], stored[ramp.p[e]][e] + 4, ramp.end[e]);
    }
    choose_indices<M>(px, mask, ramp);
    return ramp;
}

/* The ends that fit the chosen indices best, in the least squares sense. */
template <class M> bool refit_ends(const BlockPixels &px, const PixelMask &mask, const Ramp &ramp, float wanted[2][4]) {
    int a[BLOCK_PIXELS], b[BLOCK_PIXELS];
    each([&](int i) {
        b[i] = weight<M>(ramp.index[i]) & mask.in[i];
        a[i] = (64 & mask.in[i]) - b[i];
    });
    const int aa = total([&](int i) { return a[i] * a[i]; }), bb = total([&](int i) { return b[i] * b[i]; });
    const int ab = total([&](int i) { return a[i] * b[i]; });
    const float det = ((float)aa * (float)bb - (float)ab * (float)ab) / 64.0f;
    if (det < 1e2f) return false;
    for (int c = 0; c < M::CHANNELS; ++c) {
        const int ay = total([&](int i) { return a[i] * px.v[c][i]; }), by = total([&](int i) { return b[i] * px.v[c][i]; });
        wanted[0][c] = std::min(std::max(((float)bb * (float)ay - (float)ab * (float)by) / det, 0.0f), 255.0f);
        wanted[1][c] = std::min(std::max(((float)aa * (float)by - (float)ab * (float)ay) / det, 0.0f), 255.0f);
    }
    return true;
}

/* The ends of the pixels' shadow on their main axis. */
template <class M> void first_ends(const BlockPixels &px, const PixelMask &mask, float wanted[2][4]) {
    float mean[4] = {};
    int axis[4] = {}, along[BLOCK_PIXELS] = {}, lo = 0x7FFFFFFF, hi = -0x7FFFFFFF;
    const bool ramp = main_axis<M>(px, mask, mean, axis);
    std::copy(mean, mean + 4, wanted[0]);
    std::copy(mean, mean + 4, wanted[1]);
    if (!ramp) return;
    for (int c = 0; c < M::CHANNELS; ++c) each([&](int i) { along[i] += px.v[c][i] * axis[c]; });
#pragma GCC unroll 1
    for (int i = 0; i < BLOCK_PIXELS; ++i) {
        const int low = mask.in[i] ? along[i] : 0x7FFFFFFF, high = mask.in[i] ? along[i] : -0x7FFFFFFF;
        lo = low < lo ? low : lo;
        hi = high > hi ? high : hi;
    }
    float middle = 0, length = 0;
    for (int c = 0; c < M::CHANNELS; ++c) {
        middle += mean[c] * (float)axis[c];
        length += (float)axis[c] * (float)axis[c];
    }
    const float down = ((float)lo - middle) / length, up = ((float)hi - middle) / length;
    for (int c = 0; c < M::CHANNELS; ++c) {
        wanted[0][c] = std::min(std::max(mean[c] + down * (float)axis[c], 0.0f), 255.0f);
        wanted[1][c] = std::min(std::max(mean[c] + up * (float)axis[c], 0.0f), 255.0f);
    }
}

template <class M> Ramp fit(const BlockPixels &px, const PixelMask &mask) {
    float wanted[2][4] = {};
    first_ends<M>(px, mask, wanted);
    const Ramp first = store_ends<M>(px, mask, wanted);
    if (first.error <= FINE || !refit_ends<M>(px, mask, first, wanted)) return first;
    const Ramp again = store_ends<M>(px, mask, wanted);
    return again.error < first.error ? again : first;
}

} // namespace

Ramp fit_ramp_rgba(const BlockPixels &px, const PixelMask &mask) { return fit<Rgba>(px, mask); }
Ramp fit_ramp_rgb(const BlockPixels &px, const PixelMask &mask) { return fit<Rgb>(px, mask); }

} // namespace gputex
