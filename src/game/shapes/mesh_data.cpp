#include "mesh_data.hpp"

#include <cmath>

namespace daigame {

void MeshData::triangle(dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 normal_a, dai_vec3 normal_b, dai_vec3 normal_c) {
    const dai_vec3 corners[3] = { a, b, c }, normals[3] = { normal_a, normal_b, normal_c };
    for (int i = 0; i < 3; ++i) {
        dai_vertex v{};
        v.position = corners[i];
        v.normal = normals[i];
        v.u = corners[i].x;
        v.v = corners[i].z;
        indices.push_back((uint32_t)vertices.size());
        vertices.push_back(v);
    }
}

void MeshData::flat(dai_vec3 a, dai_vec3 b, dai_vec3 c) {
    const dai_vec3 u{ b.x - a.x, b.y - a.y, b.z - a.z }, w{ c.x - a.x, c.y - a.y, c.z - a.z };
    dai_vec3 n{ u.y * w.z - u.z * w.y, u.z * w.x - u.x * w.z, u.x * w.y - u.y * w.x };
    const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    n = length > 0 ? dai_vec3{ n.x / length, n.y / length, n.z / length } : dai_vec3{ 0, 1, 0 };
    triangle(a, b, c, n, n, n);
}

dai_mesh MeshData::upload(dai_renderer *r) const {
    if (vertices.empty()) return 0;
    return dai_render_mesh_create(r, vertices.data(), (uint32_t)vertices.size(), indices.data(), (uint32_t)indices.size());
}

}  // namespace daigame
