// The pixels of a picture that a mesh wears, each with a value blended from its corners.
#ifndef DAI_HUMAN_RASTER_HPP
#define DAI_HUMAN_RASTER_HPP

#include "painting.hpp"

#include <algorithm>
#include <cmath>

namespace daihuman {

inline uint8_t to_byte(double v) { return uint8_t(std::max(0.0, std::min(255.0, v + 0.5))); }

struct Corner { double x, y, value; };

/* fn(x, value, rgba) */
template <class Fn> void each_pixel_of(const Corner &a, const Corner &b, const Corner &c, Bitmap *to, const Fn &fn) {
    const double area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (std::fabs(area) < 1e-9) return;
    const int x1 = std::min(to->width - 1, int(std::max({ a.x, b.x, c.x }))), y1 = std::min(to->height - 1, int(std::max({ a.y, b.y, c.y })));
    for (int y = std::max(0, int(std::min({ a.y, b.y, c.y }))); y <= y1; ++y)
        for (int x = std::max(0, int(std::min({ a.x, b.x, c.x }))); x <= x1; ++x) {
            const double px = x + 0.5 - a.x, py = y + 0.5 - a.y;
            const double s = (px * (c.y - a.y) - (c.x - a.x) * py) / area, t = ((b.x - a.x) * py - px * (b.y - a.y)) / area;
            if (s < 0 || t < 0 || s + t > 1) continue;
            fn(x, a.value + s * (b.value - a.value) + t * (c.value - a.value), &to->rgba[(size_t(y) * size_t(to->width) + size_t(x)) * 4]);
        }
}

/* `values` one per point of the mesh. Where faces share pixels `fn` comes more than once. */
template <class Fn> void each_pixel(const ObjMesh &mesh, const std::vector<double> &values, Bitmap *to, const Fn &fn) {
    for (const auto &g : mesh.groups)
        for (const Quad &q : g.second) {
            Corner c[4];
            for (size_t k = 0; k < 4; ++k) c[k] = { mesh.uvs[q.uv[k]][0] * to->width, mesh.uvs[q.uv[k]][1] * to->height, values[q.v[k]] };
            each_pixel_of(c[0], c[1], c[2], to, fn);
            if (q.v[2] != q.v[3]) each_pixel_of(c[0], c[2], c[3], to, fn);
        }
}

} // namespace daihuman

#endif
