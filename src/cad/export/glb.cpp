#include "export.hpp"

#include "dai_gltf_scene.hpp"

#include <map>

namespace daicad {
namespace {

/* Z up to the engine's Y up. */
dai_vec3 upright(V3 v, double scale) { return dai_vec3{ (float)(v.x * scale), (float)(v.z * scale), (float)(-v.y * scale) }; }

}  // namespace

bool write_part_glb(const Part &part, const std::string &path, double metres_per_mm, std::string *error) {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
    /* One vertex per point and face: edges between faces stay crisp. */
    std::map<std::pair<int, int>, uint32_t> known;
    for (const Triangle &t : part.mesh.triangles)
        for (int i : t.v) {
            const auto slot = known.emplace(std::make_pair(i, t.face), (uint32_t)vertices.size());
            indices.push_back(slot.first->second);
            if (!slot.second) continue;
            const Face &face = part.brep.faces[(size_t)t.face];
            const V3 p = part.mesh.points[(size_t)i];
            const V3 n = mul(part.brep.surfaces[(size_t)face.surface].gradient(p), face.outward ? 1 : -1);
            dai_vertex v{};
            v.position = upright(p, metres_per_mm);
            v.normal = upright(n, 1);
            vertices.push_back(v);
        }
    daigltf::Scene scene;
    daigltf::Material metal;
    metal.name = "cad";
    metal.base_color[0] = 0.55f;
    metal.base_color[1] = 0.58f;
    metal.base_color[2] = 0.62f;
    metal.metallic = 0.6f;
    metal.roughness = 0.45f;
    scene.materials.push_back(metal);
    daigltf::Primitive primitive;
    primitive.vertices = vertices.data();
    primitive.vertex_count = (uint32_t)vertices.size();
    primitive.indices = indices.data();
    primitive.index_count = (uint32_t)indices.size();
    primitive.material = 0;
    scene.meshes.push_back({ part.name, { primitive }, {} });
    daigltf::Node node;
    node.name = part.name;
    node.mesh = 0;
    scene.nodes.push_back(node);
    return daigltf::write_glb(path.c_str(), scene, error);
}

}  // namespace daicad
