// A whole mip chain into a block format, on every core.
#ifndef DAI_GPUTEX_COMPRESS_HPP
#define DAI_GPUTEX_COMPRESS_HPP

#include "texture_data.hpp"

namespace gputex {

/* Raise it when the encoders or the mips change: cached files are made anew. */
const uint32_t ENCODER_VERSION = 2;

/* `rgba` holds RGBA8 levels, `format` is a block format. */
TextureData compress(const TextureData &rgba, Format format);

/* The largest level as RGBA8, from any format. */
std::vector<uint8_t> decompress(const TextureData &texture);

} // namespace gputex

#endif
