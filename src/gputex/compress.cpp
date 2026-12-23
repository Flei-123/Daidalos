#include "compress.hpp"

#include "../dai_parallel.hpp"
#include "blocks.hpp"

#include <algorithm>
#include <cstring>

namespace gputex {

namespace {

/* Pixels beyond the border repeat the last row or column. */
void read_block(const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t bx, uint32_t by, uint8_t *block) {
    for (uint32_t y = 0; y < 4; ++y)
        for (uint32_t x = 0; x < 4; ++x) {
            const size_t row = std::min(by * 4 + y, h - 1), column = std::min(bx * 4 + x, w - 1);
            std::memcpy(block + (y * 4 + x) * 4, rgba + (row * w + column) * 4, 4);
        }
}

} // namespace

TextureData compress(const TextureData &rgba, Format format) {
    auto *const encode = format == Format::BC5 ? encode_bc5 : encode_bc7;
    TextureData out;
    out.format = format;
    out.srgb = rgba.srgb;
    for (const Level &l : rgba.levels) out.add_level(l.w, l.h);
    for (size_t i = 0; i < out.levels.size(); ++i) {
        const Level &l = out.levels[i];
        const uint32_t across = (l.w + 3) / 4, down = (l.h + 3) / 4;
        const uint8_t *source = rgba.level(i);
        uint8_t *target = out.level(i);
        daipar::for_rows((int)down, [&](int by) {
            uint8_t block[64];
            for (uint32_t bx = 0; bx < across; ++bx) {
                read_block(source, l.w, l.h, bx, (uint32_t)by, block);
                encode(block, target + ((size_t)by * across + bx) * 16);
            }
        }, 4);
    }
    return out;
}

} // namespace gputex
