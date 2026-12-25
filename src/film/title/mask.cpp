#include "mask.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

// One box pass over a line of `n` values `stride` apart. The two pixels at the
// ends of the box count in part, so a growing blur has no steps.
void box(float *line, size_t stride, int n, float radius, std::vector<float> &scratch) {
    const int whole = (int)radius;
    const float part = radius - (float)whole, scale = 1.0f / (2 * radius + 1);
    scratch.resize((size_t)n);
    for (int i = 0; i < n; ++i) scratch[(size_t)i] = line[i * stride];
    const auto at = [&](int i) { return i < 0 || i >= n ? 0.0f : scratch[(size_t)i]; };
    float sum = 0;
    for (int i = -whole; i <= whole; ++i) sum += at(i);
    for (int i = 0; i < n; ++i) {
        line[i * stride] = (sum + part * (at(i - whole - 1) + at(i + whole + 1))) * scale;
        sum += at(i + whole + 1) - at(i - whole);
    }
}

}  // namespace

void Mask::reset(int l, int t, int w, int h) {
    left = l;
    top = t;
    width = std::max(0, w);
    height = std::max(0, h);
    cover.assign((size_t)width * height, 0.0f);
}

void stamp(Mask &mask, const uint8_t *source, size_t stride, int width, int height, int x, float y) {
    const int whole = (int)std::floor(y);
    const float part = y - (float)whole;
    for (int row = 0; row <= height; ++row) {
        const int to_y = whole + row - mask.top;
        if (to_y < 0 || to_y >= mask.height) continue;
        for (int column = 0; column < width; ++column) {
            const int to_x = x + column - mask.left;
            if (to_x < 0 || to_x >= mask.width) continue;
            const float here = row < height ? source[(size_t)row * stride + column] : 0;
            const float above = row > 0 ? source[(size_t)(row - 1) * stride + column] : 0;
            float &cover = mask.cover[(size_t)to_y * mask.width + to_x];
            cover = std::min(1.0f, cover + (here * (1 - part) + above * part) / 255.0f);
        }
    }
}

void blur(Mask &mask, float sigma) {
    if (sigma < 0.05f) return;
    // three box passes of radius r have a standard deviation of sqrt(r * (r + 1))
    const float radius = std::sqrt(sigma * sigma + 0.25f) - 0.5f;
    std::vector<float> scratch;
    for (int pass = 0; pass < 3; ++pass) {
        for (int y = 0; y < mask.height; ++y)
            box(&mask.cover[(size_t)y * mask.width], 1, mask.width, radius, scratch);
        for (int x = 0; x < mask.width; ++x)
            box(&mask.cover[(size_t)x], (size_t)mask.width, mask.height, radius, scratch);
    }
}

void paint(Picture *picture, int width, int height, const Mask &mask, const float *rgb, float opacity, int dy) {
    const int top = mask.top + dy;
    for (int y = std::max(0, -top); y < mask.height && top + y < height; ++y)
        for (int x = std::max(0, -mask.left); x < mask.width && mask.left + x < width; ++x) {
            const float cover = std::min(1.0f, mask.cover[(size_t)y * mask.width + x] * opacity);
            if (cover <= 0.001f) continue;
            const size_t at = ((size_t)(top + y) * width + mask.left + x) * 3;
            for (int c = 0; c < 3; ++c) {
                const float shown = (*picture)[at + c] + (rgb[c] * 255 - (*picture)[at + c]) * cover;
                (*picture)[at + c] = to_byte((uint32_t)(shown * FINE_STEPS + 0.5f), at + c);
            }
        }
}

}  // namespace daifilm
