#include "export.hpp"

#include "dai_gltf_scene.hpp"

#include <deque>
#include <map>

namespace daicad {
namespace {

/* Z up to the engine's Y up. */
V3 upright(V3 v) { return v3(v.x, v.z, -v.y); }
V3 lying(V3 v) { return v3(v.x, -v.z, v.y); }
dai_vec3 narrow(V3 v, double scale) { return dai_vec3{ (float)(v.x * scale), (float)(v.y * scale), (float)(v.z * scale) }; }

struct Triangles {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t>   indices;
};

Triangles triangles_of(const Part &part, double metres_per_mm) {
    Triangles out;
    /* One vertex per point and face: edges between faces stay crisp. */
    std::map<std::pair<int, int>, uint32_t> known;
    for (const Triangle &t : part.mesh.triangles)
        for (int i : t.v) {
            const auto slot = known.emplace(std::make_pair(i, t.face), (uint32_t)out.vertices.size());
            out.indices.push_back(slot.first->second);
            if (!slot.second) continue;
            const Face &face = part.brep.faces[(size_t)t.face];
            const V3 p = part.mesh.points[(size_t)i];
            const V3 n = mul(part.brep.surfaces[(size_t)face.surface].gradient(p), face.outward ? 1 : -1);
            dai_vertex v{};
            v.position = narrow(upright(p), metres_per_mm);
            v.normal = narrow(upright(n), 1);
            out.vertices.push_back(v);
        }
    return out;
}

daigltf::Material material_of(const Part &part) {
    daigltf::Material m;
    m.name = part.material.empty() ? "cad" : part.material;
    const double grey[3] = { 0.55, 0.58, 0.62 };
    /* A look is what the eye sees (sRGB), glTF wants linear light. */
    for (int i = 0; i < 3; ++i) m.base_color[i] = (float)(part.look.given ? std::pow(part.look.rgb[i], 2.2) : grey[i]);
    const bool is_metal = !part.look.given || part.is_metal;
    m.metallic = is_metal ? 0.6f : 0.0f;
    m.roughness = 0.45f;
    m.transparency = (float)(1 - part.look.opacity);
    return m;
}

/* The pose as the upright world sees it, as a quaternion x, y, z, w. */
void rotation_of(const Rigid &pose, float out[4]) {
    V3 c[3];
    const V3 axes[3] = { v3(1, 0, 0), v3(0, 1, 0), v3(0, 0, 1) };
    for (int i = 0; i < 3; ++i) c[i] = upright(pose.direction(lying(axes[i])));
    const double m[3][3] = { { c[0].x, c[1].x, c[2].x }, { c[0].y, c[1].y, c[2].y }, { c[0].z, c[1].z, c[2].z } };
    /* Four times the squares; the largest is safe to divide by. */
    const double square[4] = { 1 + m[0][0] - m[1][1] - m[2][2], 1 - m[0][0] + m[1][1] - m[2][2],
                               1 - m[0][0] - m[1][1] + m[2][2], 1 + m[0][0] + m[1][1] + m[2][2] };
    const double products[4][4] = {
        { square[0], m[1][0] + m[0][1], m[0][2] + m[2][0], m[2][1] - m[1][2] },
        { m[1][0] + m[0][1], square[1], m[2][1] + m[1][2], m[0][2] - m[2][0] },
        { m[0][2] + m[2][0], m[2][1] + m[1][2], square[2], m[1][0] - m[0][1] },
        { m[2][1] - m[1][2], m[0][2] - m[2][0], m[1][0] - m[0][1], square[3] },
    };
    int best = 0;
    for (int i = 1; i < 4; ++i)
        if (square[i] > square[best]) best = i;
    for (int i = 0; i < 4; ++i) out[i] = (float)(products[best][i] / (2 * std::sqrt(square[best])));
}

class SceneBuilder {
public:
    explicit SceneBuilder(double metres_per_mm) : scale_(metres_per_mm) {}

    void part(const Part &part) {
        buffers_.push_back(triangles_of(part, scale_));
        const Triangles &t = buffers_.back();
        daigltf::Primitive primitive;
        primitive.vertices = t.vertices.data();
        primitive.vertex_count = (uint32_t)t.vertices.size();
        primitive.indices = t.indices.data();
        primitive.index_count = (uint32_t)t.indices.size();
        primitive.material = (int)scene_.materials.size();
        scene_.materials.push_back(material_of(part));
        scene_.meshes.push_back({ part.name, { primitive }, {} });
    }

    void node(const Occurrence &o, int parent) {
        daigltf::Node n;
        n.name = o.name;
        n.parent = parent;
        n.mesh = o.part;
        const dai_vec3 move = narrow(upright(o.pose.move), scale_);
        n.translation[0] = move.x;
        n.translation[1] = move.y;
        n.translation[2] = move.z;
        rotation_of(o.pose, n.rotation);
        const int self = (int)scene_.nodes.size();
        scene_.nodes.push_back(n);
        for (const Occurrence &child : o.children) node(child, self);
    }

    bool save(const std::string &path, std::string *error) const { return daigltf::write_glb(path.c_str(), scene_, error); }

private:
    double scale_;
    daigltf::Scene scene_;
    std::deque<Triangles> buffers_;     /* the scene points into them: they must not move */
};

}  // namespace

bool write_part_glb(const Part &part, const std::string &path, double metres_per_mm, std::string *error) {
    SceneBuilder scene(metres_per_mm);
    scene.part(part);
    Occurrence only;
    only.name = part.name;
    only.part = 0;
    scene.node(only, -1);
    return scene.save(path, error);
}

bool write_glb(const Assembly &assembly, const std::string &path, double metres_per_mm, std::string *error) {
    SceneBuilder scene(metres_per_mm);
    for (const Part &p : assembly.parts) scene.part(p);
    scene.node(assembly.root, -1);
    return scene.save(path, error);
}

}  // namespace daicad
