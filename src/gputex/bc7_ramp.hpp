// Fitting a ramp of colours to the pixels of a BC7 block.
#ifndef DAI_GPUTEX_BC7_RAMP_HPP
#define DAI_GPUTEX_BC7_RAMP_HPP

#include "block_loops.hpp"

namespace gputex {

/* Channel by channel and in whole numbers, so that the compiler takes eight
 * pixels at a time: it may not reorder sums of floats. */
struct BlockPixels {
    int v[4][BLOCK_PIXELS];
};

/* -1 for the pixels a ramp has to fit, 0 for the others. */
struct PixelMask {
    int in[BLOCK_PIXELS];
};

/* One ramp: both ends as stored, their p bits, and an index per pixel. */
struct Ramp {
    int end[2][4] = {};
    int p[2] = { 0, 0 };
    int index[BLOCK_PIXELS] = {};
    int error = 0x7FFFFFFF;             /* squared, all channels and pixels */
};

/* Mode 6: 16 steps of RGBA, 7 bits per end and a p bit for each. */
Ramp fit_ramp_rgba(const BlockPixels &px, const PixelMask &mask);
/* Mode 1: 8 steps of RGB, 6 bits per end and one p bit for both. */
Ramp fit_ramp_rgb(const BlockPixels &px, const PixelMask &mask);

/* The one of the 64 ways to cut a block in two whose halves are each closest to a straight ramp. */
int best_partition(const BlockPixels &px);
/* The pixels of the first or second half. */
const PixelMask &half_mask(int partition, int half);

} // namespace gputex

#endif
