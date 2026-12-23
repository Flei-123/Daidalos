#include "blocks.hpp"

#include <algorithm>
#include <cstdlib>

namespace gputex {

namespace {

const int STEPS = 8;
/* Pulling the ends of the ramp in by a little often fits the middle better. */
const int MAX_INSET = 2;

struct Fit {
    int hi, lo, error;
    uint8_t index[16];
};

Fit fit_ramp(const int *value, int hi, int lo) {
    int step[STEPS] = { hi, lo };
    for (int i = 2; i < STEPS; ++i) step[i] = ((STEPS - i) * hi + (i - 1) * lo + 3) / 7;
    Fit fit = { hi, lo, 0, {} };
    for (int p = 0; p < 16; ++p) {
        int best = 1 << 20;
        for (int i = 0; i < STEPS; ++i) {
            const int off = value[p] - step[i], error = off * off;
            if (error < best) { best = error; fit.index[p] = (uint8_t)i; }
        }
        fit.error += best;
    }
    return fit;
}

/* One BC4 block: two ends, the larger one first, and 3 bits per pixel. */
void encode_channel(const uint8_t *rgba, int channel, uint8_t *out) {
    int value[16];
    for (int p = 0; p < 16; ++p) value[p] = rgba[p * 4 + channel];
    const int hi = *std::max_element(value, value + 16), lo = *std::min_element(value, value + 16);
    Fit best = fit_ramp(value, hi, lo);
    for (int a = 0; a <= MAX_INSET && best.error; ++a)
        for (int b = 0; b <= MAX_INSET; ++b) {
            if (hi - a <= lo + b) continue;
            const Fit fit = fit_ramp(value, hi - a, lo + b);
            if (fit.error < best.error) best = fit;
        }
    uint64_t bits = 0;
    for (int p = 0; p < 16; ++p) bits |= (uint64_t)best.index[p] << (3 * p);
    out[0] = (uint8_t)best.hi;
    out[1] = (uint8_t)best.lo;
    for (int i = 0; i < 6; ++i) out[2 + i] = (uint8_t)(bits >> (8 * i));
}

} // namespace

void encode_bc5(const uint8_t *rgba, uint8_t *out) {
    encode_channel(rgba, 0, out);
    encode_channel(rgba, 1, out + 8);
}

} // namespace gputex
