#include "texture_data.hpp"

namespace gputex {

size_t level_bytes(Format format, uint32_t w, uint32_t h) {
    if (format == Format::RGBA8) return (size_t)w * h * 4;
    return (size_t)((w + 3) / 4) * ((h + 3) / 4) * 16;
}

void TextureData::add_level(uint32_t w, uint32_t h) {
    Level level;
    level.w = w;
    level.h = h;
    level.offset = bytes.size();
    level.size = level_bytes(format, w, h);
    if (bytes.empty()) bytes.reserve(level.size / 3 * 4 + 1024);    /* room for the whole chain, or every level moves it */
    levels.push_back(level);
    bytes.resize(bytes.size() + level.size);
}

} // namespace gputex
