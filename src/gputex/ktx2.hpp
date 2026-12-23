// KTX 2.0 files (Khronos), the container for textures in GPU formats.
#ifndef DAI_GPUTEX_KTX2_HPP
#define DAI_GPUTEX_KTX2_HPP

#include "texture_data.hpp"

#include <string>

namespace gputex {

bool is_ktx2(const uint8_t *file, size_t size);

std::vector<uint8_t> write_ktx2(const TextureData &texture);

/* One 2D picture in RGBA8, BC5 or BC7. Anything else - cube maps, arrays, other
 * formats, supercompression - is refused by name. */
bool read_ktx2(const uint8_t *file, size_t size, TextureData *out, std::string *err);

} // namespace gputex

#endif
