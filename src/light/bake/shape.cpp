#include "shape.hpp"

#include <cmath>

namespace dailight {

namespace {

/* Normals lean the other way under an uneven scale, see shaders/mesh.vert. */
V3 scaled_normal(const dai_vec3 &n, const dai_vec3 &scale) {
    const auto divisor = [](float s) { return std::fmax(std::fabs((double)s), 1e-6); };
    const V3 leaned = v3(n.x / divisor(scale.x), n.y / divisor(scale.y), n.z / divisor(scale.z));
    const double len = length(leaned);
    return len > 0 ? mul(leaned, 1 / len) : v3(0, 1, 0);
}

} // namespace

daimodel::TriMesh in_metres(const std::vector<dai_vertex> &vertices, const std::vector<uint32_t> &indices,
                            dai_vec3 scale, float stretch) {
    daimodel::TriMesh out;
    out.idx = indices;
    out.pos.reserve(vertices.size());
    out.nrm.reserve(vertices.size());
    for (const dai_vertex &v : vertices) {
        const double y = (double)v.position.y * scale.y + (double)v.cap * stretch;
        out.pos.push_back(v3((double)v.position.x * scale.x, y, (double)v.position.z * scale.z));
        out.nrm.push_back(scaled_normal(v.normal, scale));
    }
    return out;
}

} // namespace dailight
