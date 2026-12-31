#include "blocks.hpp"

#include "block_loops.hpp"

#include <algorithm>
#include <cstdlib>

namespace gputex {

namespace {

const int STEPS = 8;
const int SEVENTH = 9363;               /* of 65536: divides exactly up to 7 * 255 + 6 */
const int FINE = 6;                     /* squared error of a block (52 dB) that needs no better ramp */
/* Pulling the ends of the ramp in by a little often fits the middle better. */
const int MAX_INSET = 2;

struct Fit {
    int hi, lo, error;
};

/* Which of the steps from hi down to lo each value is nearest to, and how far off they are together. */
Fit fit_ramp(const int *value, int hi, int lo, int *down) {
    const int range = std::max(hi - lo, 1);
    const float scale = (float)(STEPS - 1) / (float)range;
    each([&](int p) {
        const int below = hi > value[p] ? hi - value[p] : 0, step = (int)((float)below * scale + 0.5f);
        down[p] = step < STEPS - 1 ? step : STEPS - 1;
    });
    const int error = total([&](int p) {
        const int off = value[p] - (((STEPS - 1) * hi - down[p] * (hi - lo) + 3) * SEVENTH >> 16);
        return off * off;
    });
    return { hi, lo, error };
}

/* One BC4 block: two ends, the larger one first, and 3 bits per pixel. */
void encode_channel(const uint8_t *rgba, int channel, uint8_t *out) {
    int value[BLOCK_PIXELS], down[BLOCK_PIXELS], tried[BLOCK_PIXELS];
    for (int p = 0; p < BLOCK_PIXELS; ++p) value[p] = rgba[p * 4 + channel];
    const int hi = *std::max_element(value, value + BLOCK_PIXELS), lo = *std::min_element(value, value + BLOCK_PIXELS);
    Fit best = fit_ramp(value, hi, lo, down);
    if (best.error > FINE)
        for (int a = 0; a <= MAX_INSET; ++a)
            for (int b = 0; b <= MAX_INSET; ++b) {
                if (a + b == 0 || hi - a <= lo + b) continue;
                const Fit fit = fit_ramp(value, hi - a, lo + b, tried);
                if (fit.error >= best.error) continue;
                best = fit;
                std::copy(tried, tried + BLOCK_PIXELS, down);
            }
    uint64_t bits = 0;                  /* stored as hi, lo, then those between */
    for (int p = 0; p < BLOCK_PIXELS; ++p)
        bits |= (uint64_t)(down[p] == 0 ? 0 : down[p] == STEPS - 1 ? 1 : down[p] + 1) << (3 * p);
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
