// One block of 4 x 4 pixels, packed and unpacked.
#ifndef DAI_GPUTEX_BLOCKS_HPP
#define DAI_GPUTEX_BLOCKS_HPP

#include <cstdint>

namespace gputex {

/* 16 RGBA8 pixels, row by row, to 16 bytes. Modes 1 and 6: one or two colour
 * ramps per block, alpha only where a pixel is not opaque. */
void encode_bc7(const uint8_t *rgba, uint8_t *out);

/* Red and green alone, each with 8 grey steps of its own. */
void encode_bc5(const uint8_t *rgba, uint8_t *out);

/* And back to 16 RGBA8 pixels. BC7 knows every mode, not just the two above. */
void decode_bc7(const uint8_t *block, uint8_t *rgba);
/* Blue is what completes red and green to a direction, as for a normal map. */
void decode_bc5(const uint8_t *block, uint8_t *rgba);

} // namespace gputex

#endif
