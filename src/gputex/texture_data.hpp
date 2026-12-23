// A texture as the GPU takes it: a format and every mip level.
#ifndef DAI_GPUTEX_TEXTURE_DATA_HPP
#define DAI_GPUTEX_TEXTURE_DATA_HPP

#include <cstddef>
#include <cstdint>
#include <vector>

namespace gputex {

enum class Format { RGBA8, BC7, BC5 };

/* Bytes of one level; block formats round up to whole 4 x 4 blocks. */
size_t level_bytes(Format format, uint32_t w, uint32_t h);

struct Level {
    uint32_t w = 0, h = 0;
    size_t   offset = 0, size = 0;     /* in TextureData::bytes */
};

struct TextureData {
    Format format = Format::RGBA8;
    bool   srgb = false;
    std::vector<Level>   levels;       /* the largest first */
    std::vector<uint8_t> bytes;

    void add_level(uint32_t w, uint32_t h);
    uint8_t       *level(size_t i) { return bytes.data() + levels[i].offset; }
    const uint8_t *level(size_t i) const { return bytes.data() + levels[i].offset; }
};

} // namespace gputex

#endif
