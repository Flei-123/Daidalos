// Encoders for one block of 4 x 4 pixels.
#ifndef DAI_GPUTEX_BLOCKS_HPP
#define DAI_GPUTEX_BLOCKS_HPP

#include <cstdint>

namespace gputex {

/* 16 RGBA8 pixels, row by row, to 16 bytes. Modes 1 and 6: one or two colour
 * ramps per block, alpha only where a pixel is not opaque. */
void encode_bc7(const uint8_t *rgba, uint8_t *out);

/* Red and green alone, each with 8 grey steps of its own. */
void encode_bc5(const uint8_t *rgba, uint8_t *out);

} // namespace gputex

#endif
