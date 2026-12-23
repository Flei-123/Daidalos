// Triangles and levels of detail out of a parsed glTF, shared by the importer
// (dai_gltf.cpp) and the geometry reader (dai_gltf_geom.cpp).
#ifndef DAI_GLTF_MESH_HPP
#define DAI_GLTF_MESH_HPP

#include "dai_gltf_common.hpp"

namespace {

struct Geometry {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t>   indices;
};

inline bool has_triangles(const Value *prim) {
    const Value *attributes = prim ? prim->get("attributes") : nullptr;
    return attributes && prim->int_at("mode", 4) == 4 && attributes->int_at("POSITION", -1) >= 0;
}

inline void shade_flat(Geometry &g) {
    for (size_t t = 0; t + 2 < g.indices.size(); t += 3) {
        dai_vertex &A = g.vertices[g.indices[t]], &B = g.vertices[g.indices[t + 1]], &C = g.vertices[g.indices[t + 2]];
        const float e1[3] = { B.position.x - A.position.x, B.position.y - A.position.y, B.position.z - A.position.z };
        const float e2[3] = { C.position.x - A.position.x, C.position.y - A.position.y, C.position.z - A.position.z };
        float n[3] = { e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0] };
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len > 1e-12f) { n[0] /= len; n[1] /= len; n[2] /= len; }
        A.normal = B.normal = C.normal = { n[0], n[1], n[2] };
    }
}

inline void set_skin(dai_vertex &v, const float *joints, const float *weights) {
    float sum = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const int joint = (int)(joints[k] + 0.5f);
        v.joints[k] = (uint8_t)(joint < 0 ? 0 : (joint > 255 ? 255 : joint));
        v.weights[k] = weights[k];
        sum += weights[k];
    }
    // exporters are not always exact; the shader divides by the sum anyway,
    // but normalising here keeps the data honest
    if (sum > 1e-6f) for (int k = 0; k < 4; ++k) v.weights[k] /= sum;
}

/* One primitive that has_triangles(). Missing normals become flat shading. */
inline bool read_geometry(Loader &ld, const Value *prim, Geometry &out) {
    const Value *attributes = prim->get("attributes");
    std::vector<float> pos, nrm, uv, jnt, wgt;
    size_t count = 0;
    if (!ld.read_accessor_float(attributes->int_at("POSITION", -1), 3, pos, &count)) return false;
    auto optional = [&](const char *name, int components, std::vector<float> &values) {
        const int accessor = attributes->int_at(name, -1);
        if (accessor >= 0) ld.read_accessor_float(accessor, components, values, nullptr);
        if (values.size() < count * (size_t)components) values.clear();
    };
    optional("NORMAL", 3, nrm);
    optional("TEXCOORD_0", 2, uv);
    optional("JOINTS_0", 4, jnt);
    optional("WEIGHTS_0", 4, wgt);

    const int indices = prim->int_at("indices", -1);
    if (indices >= 0) {
        if (!ld.read_indices(indices, out.indices)) return false;
        for (uint32_t i : out.indices)
            if (i >= count) return ld.fail("vertex index %d is out of range", (int)i);
    } else {
        out.indices.resize(count);
        for (size_t k = 0; k < count; ++k) out.indices[k] = (uint32_t)k;
    }

    out.vertices.assign(count, dai_vertex{});
    for (size_t v = 0; v < count; ++v) {
        dai_vertex &d = out.vertices[v];
        d.position = { pos[v * 3], pos[v * 3 + 1], pos[v * 3 + 2] };
        d.normal = nrm.empty() ? dai_vec3{ 0, 1, 0 } : dai_vec3{ nrm[v * 3], nrm[v * 3 + 1], nrm[v * 3 + 2] };
        if (!uv.empty()) { d.u = uv[v * 2]; d.v = uv[v * 2 + 1]; }
        if (!jnt.empty() && !wgt.empty()) set_skin(d, &jnt[v * 4], &wgt[v * 4]);
    }
    if (nrm.empty()) shade_flat(out);
    return true;
}

/* Which meshes are only coarser versions of another one (MSFT_lod on nodes).
 * MSFT_screencoverage holds, per level, the screen size below which the NEXT
 * one is drawn - the meaning of dai_mesh_lod_level::screen_size. */
class LodTable {
public:
    struct Level { int mesh; float screen_size; };

    explicit LodTable(const Value &root) {
        const Value *nodes = root.get("nodes"), *meshes = root.get("meshes");
        level_node_.assign(nodes ? nodes->size() : 0, 0);
        level_mesh_.assign(meshes ? meshes->size() : 0, 0);
        levels_.resize(level_mesh_.size());
        for (size_t i = 0; i < level_node_.size(); ++i) add_node(*nodes, *nodes->at(i));
        // a mesh that is also placed on its own stays a mesh
        for (size_t i = 0; i < level_node_.size(); ++i) {
            const int mesh = nodes->at(i)->int_at("mesh", -1);
            if (!level_node_[i] && valid(mesh)) level_mesh_[(size_t)mesh] = 0;
        }
    }

    bool is_level_node(size_t node) const { return node < level_node_.size() && level_node_[node]; }
    bool is_level_mesh(size_t mesh) const { return mesh < level_mesh_.size() && level_mesh_[mesh]; }
    /* finest first, without the mesh itself */
    const std::vector<Level> &levels(size_t mesh) const { return levels_[mesh]; }

private:
    bool valid(int mesh) const { return mesh >= 0 && (size_t)mesh < level_mesh_.size(); }

    void add_node(const Value &nodes, const Value &node) {
        const Value *extensions = node.get("extensions"), *extras = node.get("extras");
        const Value *lod = extensions ? extensions->get("MSFT_lod") : nullptr;
        const Value *ids = lod ? lod->get("ids") : nullptr;
        const Value *coverage = extras ? extras->get("MSFT_screencoverage") : nullptr;
        const int mesh = node.int_at("mesh", -1);
        const bool wanted = coverage && valid(mesh) && levels_[(size_t)mesh].empty();
        float previous = 0.0f;
        bool usable = wanted;
        for (size_t i = 0; ids && i < ids->size(); ++i) {
            const int id = ids->at(i)->integer(-1);
            if (id < 0 || (size_t)id >= level_node_.size()) { usable = false; continue; }
            level_node_[(size_t)id] = 1;
            const int coarse = nodes.at((size_t)id)->int_at("mesh", -1);
            if (!valid(coarse)) { usable = false; continue; }
            level_mesh_[(size_t)coarse] = 1;
            const Value *size = wanted ? coverage->at(i) : nullptr;
            const float screen = size ? (float)size->num(0) : 0.0f;
            // the renderer wants falling sizes; levels after a bad one are unreachable
            usable = usable && screen > 0.0f && (i == 0 || screen < previous) && i + 1 < DAI_MAX_LOD_LEVELS;
            if (usable) levels_[(size_t)mesh].push_back({ coarse, screen });
            previous = screen;
        }
    }

    std::vector<char>               level_node_, level_mesh_;
    std::vector<std::vector<Level>> levels_;
};

} // namespace

#endif // DAI_GLTF_MESH_HPP
