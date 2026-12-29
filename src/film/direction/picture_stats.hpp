// Brightness and colour of parts of a picture.
#ifndef DAI_FILM_DIRECTION_PICTURE_STATS_HPP
#define DAI_FILM_DIRECTION_PICTURE_STATS_HPP

#include "../pixels.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace direction {

struct Area {
    int left = 0, top = 0, right = 0, bottom = 0;
    bool holds(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
};

struct Stats {
    float rgb[3] = { 0, 0, 0 };     // means, 0..1
    float luma = 0, spread = 0;     // mean and standard deviation of the brightness
    int count = 0;
};

// Of the pixels of `in` that `out_of` does not hold.
inline Stats stats_of(const Picture &picture, int width, int height, Area in, Area out_of = Area()) {
    Stats s;
    double squares = 0, luma = 0, rgb[3] = { 0, 0, 0 };
    for (int y = std::max(0, in.top); y < std::min(height, in.bottom); ++y)
        for (int x = std::max(0, in.left); x < std::min(width, in.right); ++x) {
            if (out_of.holds(x, y)) continue;
            const uint8_t *p = &picture[((size_t)y * width + x) * 3];
            const double l = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255;
            for (int i = 0; i < 3; ++i) rgb[i] += p[i] / 255.0;
            luma += l;
            squares += l * l;
            ++s.count;
        }
    if (!s.count) return s;
    for (int i = 0; i < 3; ++i) s.rgb[i] = (float)(rgb[i] / s.count);
    s.luma = (float)(luma / s.count);
    s.spread = (float)std::sqrt(std::max(0.0, squares / s.count - (double)s.luma * s.luma));
    return s;
}

}  // namespace direction
}  // namespace daifilm

#endif
