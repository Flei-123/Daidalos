// The mip chain of an RGBA8 picture.
#ifndef DAI_GPUTEX_MIPS_HPP
#define DAI_GPUTEX_MIPS_HPP

#include "texture_data.hpp"

namespace gputex {

/* What a texel means, and so how four of them become one. */
enum class Content {
    COLOUR,      /* sRGB: averaged as light; leaves keep their coverage */
    COVERED,     /* likewise, alpha is a share and weighs the colour */
    DATA,        /* averaged as it is                               */
    NORMAL,      /* directions: averaged and made unit length again */
};

/* Levels down to 1 x 1. */
TextureData build_mips(const uint8_t *rgba, uint32_t w, uint32_t h, Content content);

} // namespace gputex

#endif
