#include "mips.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace gputex {

namespace {

float light_of(int stored) {
    const float v = (float)stored / 255.0f;
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

const std::array<float, 256> &light_table() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t;
        for (int i = 0; i < 256; ++i) t[(size_t)i] = light_of(i);
        return t;
    }();
    return table;
}

uint8_t stored_light(float light) {
    const std::array<float, 256> &table = light_table();
    const size_t above = (size_t)(std::lower_bound(table.begin(), table.end(), light) - table.begin());
    if (above == 0) return 0;
    if (above == 256) return 255;
    return (uint8_t)(light - table[above - 1] < table[above] - light ? above - 1 : above);
}

uint8_t to_byte(float v) { return (uint8_t)(std::min(std::max(v, 0.0f), 255.0f) + 0.5f); }

void average_colour(const uint8_t *const from[4], uint8_t *to) {
    const std::array<float, 256> &table = light_table();
    for (int c = 0; c < 3; ++c) {
        float sum = 0;
        for (int i = 0; i < 4; ++i) sum += table[from[i][c]];
        to[c] = stored_light(sum * 0.25f);
    }
    to[3] = (uint8_t)((from[0][3] + from[1][3] + from[2][3] + from[3][3] + 2) / 4);
}

void average_data(const uint8_t *const from[4], uint8_t *to) {
    for (int c = 0; c < 4; ++c) to[c] = (uint8_t)((from[0][c] + from[1][c] + from[2][c] + from[3][c] + 2) / 4);
}

void average_normal(const uint8_t *const from[4], uint8_t *to) {
    average_data(from, to);
    float n[3], square = 0;
    for (int c = 0; c < 3; ++c) {
        n[c] = (float)(from[0][c] + from[1][c] + from[2][c] + from[3][c]) / 510.0f - 1.0f;
        square += n[c] * n[c];
    }
    if (square < 1e-6f) return;
    for (int c = 0; c < 3; ++c) to[c] = to_byte((n[c] / std::sqrt(square) * 0.5f + 0.5f) * 255.0f);
}

} // namespace

TextureData build_mips(const uint8_t *rgba, uint32_t w, uint32_t h, Content content) {
    auto *const average = content == Content::COLOUR ? average_colour
                        : content == Content::NORMAL ? average_normal : average_data;
    TextureData out;
    out.srgb = content == Content::COLOUR;
    for (uint32_t lw = w, lh = h; ; lw = std::max(1u, lw / 2), lh = std::max(1u, lh / 2)) {
        out.add_level(lw, lh);
        if (lw == 1 && lh == 1) break;
    }
    std::memcpy(out.level(0), rgba, out.levels[0].size);
    for (size_t i = 1; i < out.levels.size(); ++i) {
        const Level &from = out.levels[i - 1], &to = out.levels[i];
        const uint8_t *source = out.level(i - 1);
        uint8_t *target = out.level(i);
        daipar::for_rows((int)to.h, [&](int y) {
            const uint32_t y0 = std::min((uint32_t)y * 2, from.h - 1), y1 = std::min(y0 + 1, from.h - 1);
            for (uint32_t x = 0; x < to.w; ++x) {
                const uint32_t x0 = std::min(x * 2, from.w - 1), x1 = std::min(x0 + 1, from.w - 1);
                const uint8_t *const four[4] = {
                    source + ((size_t)y0 * from.w + x0) * 4, source + ((size_t)y0 * from.w + x1) * 4,
                    source + ((size_t)y1 * from.w + x0) * 4, source + ((size_t)y1 * from.w + x1) * 4 };
                average(four, target + ((size_t)y * to.w + x) * 4);
            }
        }, 32);
    }
    return out;
}

} // namespace gputex
