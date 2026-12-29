// Reading the pictures of worn surfaces.
#include "material.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

/* Four neighbours mixed; colours are averaged as stored, close enough between
 * neighbouring pixels. Pictures repeat beyond their edge. */
void bilinear(const std::vector<uint8_t> &rgba, int w, int h, const Uv &uv, double out[4]) {
    const double x = uv[0] * w - 0.5, y = uv[1] * h - 0.5, fx = x - std::floor(x), fy = y - std::floor(y);
    const auto wrap = [](long long v, int n) { return size_t(((v % n) + n) % n); };
    const size_t x0 = wrap((long long)std::floor(x), w), x1 = wrap((long long)std::floor(x) + 1, w);
    const size_t y0 = wrap((long long)std::floor(y), h), y1 = wrap((long long)std::floor(y) + 1, h);
    for (size_t c = 0; c < 4; ++c) {
        const auto at = [&](size_t px, size_t py) { return double(rgba[(py * size_t(w) + px) * 4 + c]); };
        out[c] = ((at(x0, y0) * (1 - fx) + at(x1, y0) * fx) * (1 - fy) + (at(x0, y1) * (1 - fx) + at(x1, y1) * fx) * fy) / 255;
    }
}

double shine_at(const Picture &p, const Uv &uv) {
    double out = 1;
    for (const Shine &s : p.shine) {
        const double u = (uv[0] - s.u) / s.reach_u, v = (uv[1] - s.v) / s.reach_v, edge = std::max(0.0, 1 - u * u - v * v);
        out *= 1 + (s.factor - 1) * edge * (2 - edge);
    }
    return out;
}

} // namespace

Sample look_up(const Material &m, const Uv &uv, V3 *normal, double *alpha) {
    const Picture &p = *m.picture;
    Sample s;
    s.color = p.tint;
    s.roughness = m.roughness * shine_at(p, uv);
    s.metallic = m.metallic;
    *normal = v3(0, 0, 1);
    *alpha = 1;
    double c[4];
    if (!p.rgba.empty()) {
        bilinear(p.rgba, p.width, p.height, uv, c);
        s.color = v3(c[0] * p.tint.x, c[1] * p.tint.y, c[2] * p.tint.z);
        if (p.holes) *alpha = c[3];
    }
    if (!p.normal.empty()) {
        bilinear(p.normal, p.normal_width, p.normal_height, uv, c);
        *normal = v3(c[0] * 2 - 1, c[1] * 2 - 1, std::max(0.1, c[2] * 2 - 1));
    }
    return s;
}

} // namespace daimodel
