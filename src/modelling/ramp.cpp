#include "ramp.hpp"

#include <algorithm>

namespace daimodel {

namespace {

const int kShades = 16, kSize = 64;

/* From the low to the high end of the piece: a lamp shade, a chimney. */
void ramp_along(int axis, TriMesh &m) {
    V3 lo, hi;
    bounds(m, &lo, &hi);
    auto at = [axis](V3 p) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; };
    const double from = at(lo), length = std::max(1e-9, at(hi) - from);
    m.uv.clear();
    for (V3 p : m.pos) m.uv.push_back(Uv{ { 0.5f, static_cast<float>((at(p) - from) / length) } });
}

} // namespace

V3 ramp_colour(const Material &m, double u, double v) {
    const size_t stops = m.gradient.size();
    const double at = std::max(0.0, std::min(1.0, v)) * (stops - 1);
    const size_t i = std::min(stops - 1, static_cast<size_t>(at));
    const V3 c = lerp(m.gradient[i], m.gradient[std::min(stops - 1, i + 1)], at - i);
    const int column = std::max(0, std::min(kShades - 1, static_cast<int>(u * kShades)));
    const double shade = 0.7 + 0.6 * (column + 0.5) / kShades;
    auto lit = [shade](double x) { return std::max(0.0, std::min(1.0, x * shade)); };
    return v3(lit(c.x), lit(c.y), lit(c.z));
}

Maps ramp_maps(const Material &m) {
    Maps maps;
    maps.size = kSize;
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x) {
            const V3 c = ramp_colour(m, (x + 0.5) / kSize, (y + 0.5) / kSize);
            for (double channel : { c.x, c.y, c.z }) maps.base.push_back(static_cast<uint8_t>(channel * 255 + 0.5));
            maps.base.push_back(255);
        }
    return maps;
}

TriMesh with_ramp_uv(const TriMesh &mesh, const Material &m) {
    TriMesh out = mesh;
    if (m.ramp_axis >= 0) ramp_along(m.ramp_axis, out);
    if (out.uv.empty()) out.uv.assign(out.pos.size(), Uv{ { 0.5f, 0.5f } });
    return out;
}

} // namespace daimodel
