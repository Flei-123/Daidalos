#include "points.hpp"

#include <cstdint>

namespace daimotion {
namespace autorig {

std::vector<V3> surface_points(const TriMesh &m, double spacing) {
    std::vector<V3> out;
    for (size_t t = 0; t + 2 < m.idx.size(); t += 3) {
        const V3 a = m.pos[m.idx[t]], b = m.pos[m.idx[t + 1]], c = m.pos[m.idx[t + 2]];
        const double longest = std::max({ length(sub(b, a)), length(sub(c, b)), length(sub(a, c)) });
        const int steps = std::max(1, static_cast<int>(longest / spacing));
        /* a barycentric grid: no random numbers, the same file gives the same rig */
        for (int i = 0; i <= steps; ++i)
            for (int k = 0; i + k <= steps; ++k)
                out.push_back(add(a, add(mul(sub(b, a), double(i) / steps), mul(sub(c, a), double(k) / steps))));
    }
    return out;
}

Box box_of(const std::vector<V3> &points) {
    Box b{ points.empty() ? V3{} : points.front(), points.empty() ? V3{} : points.front() };
    for (const V3 &p : points) {
        b.low.x = std::min(b.low.x, p.x); b.high.x = std::max(b.high.x, p.x);
        b.low.y = std::min(b.low.y, p.y); b.high.y = std::max(b.high.y, p.y);
        b.low.z = std::min(b.low.z, p.z); b.high.z = std::max(b.high.z, p.z);
    }
    return b;
}

} // namespace autorig
} // namespace daimotion
