// Several pictures of one size in one PNG, filled row by row.
#ifndef DAI_AGENT_CONTACT_SHEET_HPP
#define DAI_AGENT_CONTACT_SHEET_HPP

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace daiimg {   // src/dai_image.cpp
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
}

namespace daiagent {

struct ContactSheet {
    uint32_t tile_w, tile_h, columns, rows;
    std::vector<uint8_t> pixels;   // RGBA

    ContactSheet(uint32_t width, uint32_t height, size_t count, int wanted_columns)
        : tile_w(width), tile_h(height) {
        columns = (uint32_t)(wanted_columns < 1 ? 1 : wanted_columns);
        if (columns > count) columns = (uint32_t)count;
        rows = (uint32_t)((count + columns - 1) / columns);
        pixels.assign((size_t)tile_w * columns * tile_h * rows * 4, 0);
    }

    size_t tile_bytes() const { return (size_t)tile_w * tile_h * 4; }

    void place(size_t index, const std::vector<uint8_t> &tile) {
        const size_t x = (index % columns) * tile_w, y = (index / columns) * tile_h;
        for (uint32_t row = 0; row < tile_h; ++row)
            std::memcpy(&pixels[((y + row) * tile_w * columns + x) * 4],
                        &tile[(size_t)row * tile_w * 4], (size_t)tile_w * 4);
    }

    bool write(const std::string &path) const {
        return daiimg::write_png_rgb(path.c_str(), pixels.data(), tile_w * columns, tile_h * rows);
    }
};

}  // namespace daiagent

#endif
