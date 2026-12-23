#include "displace.hpp"

#include "noise.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace daimodel {

double displacement(const Json &layers, V3 p) {
    double offset = 0;
    for (size_t i = 0; i < layers.size(); ++i) {
        const Json &d = *layers.at(i);
        const V3 q = mul(p, 1.0 / std::max(1e-6, number(d, "scale", 1)));
        const uint32_t seed = static_cast<uint32_t>(integer(d, "seed", 1));
        const int octaves = integer(d, "octaves", 4);
        const std::string kind = text(d, "pattern", "fbm");
        const double v = kind == "ridged" ? ridged(q, octaves, seed) - 0.5
                         : kind == "cells" ? std::min(1.0, voronoi(q, seed).f1) - 0.5
                                           : fbm(q, octaves, seed);
        offset += v * number(d, "amount", 0.05);
    }
    return offset;
}

double displacement_reach(const Json &layers) {
    double reach = 0;
    for (size_t i = 0; i < layers.size(); ++i) reach += std::fabs(number(*layers.at(i), "amount", 0.05));
    return reach;
}

/* Everything at one position moves along one shared normal, so hard edges and
 * seams do not crack open. */
void displace_vertices(TriMesh &m, const Json &layers) {
    TriMesh welded = weld(m, 1e-5);
    compute_normals(welded, 180);
    std::map<std::array<long long, 3>, V3> normal_at;
    auto key = [](V3 p) {
        return std::array<long long, 3>{ std::llround(p.x * 1e5), std::llround(p.y * 1e5), std::llround(p.z * 1e5) };
    };
    for (size_t i = 0; i < welded.pos.size(); ++i) normal_at[key(welded.pos[i])] = welded.nrm[i];
    for (V3 &p : m.pos) {
        auto found = normal_at.find(key(p));
        if (found != normal_at.end()) p = add(p, mul(found->second, displacement(layers, p)));
    }
}

} // namespace daimodel
