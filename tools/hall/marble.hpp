// Four polished stone tiles, two light and two dark, as one repeating texture.
#ifndef DAI_HALL_MARBLE_HPP
#define DAI_HALL_MARBLE_HPP

#include <cstdint>
#include <vector>

namespace hall {

const uint32_t kMarblePixels = 512;

// sRGB, RGBA, `size` x `size`.
std::vector<uint8_t> marble_tiles(uint32_t size);

} // namespace hall

#endif
