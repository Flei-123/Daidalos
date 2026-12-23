#include "marble.hpp"

#include <cmath>

namespace hall {
namespace {

float hash(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

float value_noise(float x, float y) {
    const int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - (float)ix, fy = y - (float)iy;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    const float top = hash(ix, iy) + (hash(ix + 1, iy) - hash(ix, iy)) * fx;
    const float bottom = hash(ix, iy + 1) + (hash(ix + 1, iy + 1) - hash(ix, iy + 1)) * fx;
    return top + (bottom - top) * fy;
}

float turbulence(float x, float y) {
    float sum = 0.0f, weight = 0.5f;
    for (int octave = 0; octave < 5; ++octave) {
        sum += weight * value_noise(x, y);
        x = x * 2.03f + 17.1f;
        y = y * 2.03f + 9.2f;
        weight *= 0.5f;
    }
    return sum;
}

} // namespace

std::vector<uint8_t> marble_tiles(uint32_t size) {
    const float light[3] = { 226, 218, 203 }, light_vein[3] = { 158, 146, 130 };
    const float dark[3] = { 30, 29, 31 }, dark_vein[3] = { 118, 108, 98 };
    std::vector<uint8_t> px((size_t)size * size * 4);
    for (uint32_t y = 0; y < size; ++y) {
        for (uint32_t x = 0; x < size; ++x) {
            const float u = 2.0f * (float)x / (float)size, v = 2.0f * (float)y / (float)size;
            const bool is_dark = ((int)u + (int)v) % 2 != 0;
            // every tile is cut from another place of the stone
            const float sx = u * 2.2f + 31.0f * (float)((int)u + 2 * (int)v), sy = v * 2.2f;
            const float ridge = 1.0f - std::fabs(std::sin((sx + sy * 0.6f + 5.0f * turbulence(sx, sy)) * 2.0f));
            const float vein = std::pow(ridge, 7.0f) * (is_dark ? 0.7f : 0.9f);
            const float edge = std::fmin(std::fmin(u - std::floor(u), std::ceil(u + 1e-6f) - u),
                                         std::fmin(v - std::floor(v), std::ceil(v + 1e-6f) - v));
            const float joint = edge < 0.006f ? 0.45f : 1.0f;
            for (int c = 0; c < 3; ++c) {
                const float stone = is_dark ? dark[c] + (dark_vein[c] - dark[c]) * vein
                                            : light[c] + (light_vein[c] - light[c]) * vein;
                px[((size_t)y * size + x) * 4 + (size_t)c] = (uint8_t)(stone * joint);
            }
            px[((size_t)y * size + x) * 4 + 3] = 255;
        }
    }
    return px;
}

} // namespace hall
