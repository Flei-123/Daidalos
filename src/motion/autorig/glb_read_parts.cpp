#include "glb_skin.hpp"

#include "../../dai_gltf_common.hpp"
#include "../../dai_gltf_mesh.hpp"

#include <cstring>

namespace daimotion {
namespace autorig {

namespace {

const int kMaxDepth = 256;

void floats(const Value *a, float *out, int n) {
    for (int i = 0; a && i < n && a->at(i); ++i) out[i] = static_cast<float>(a->at(i)->num());
}

M4 local_of(const Value &node) {
    if (const Value *m = node.get("matrix")) {
        M4 matrix = m4_identity();
        floats(m, matrix.m, 16);
        return matrix;
    }
    float t[3] = { 0, 0, 0 }, r[4] = { 0, 0, 0, 1 }, s[3] = { 1, 1, 1 };
    floats(node.get("translation"), t, 3);
    floats(node.get("rotation"), r, 4);
    floats(node.get("scale"), s, 3);
    return m4_trs(t, r, s);
}

std::vector<M4> world_matrices(const Value &nodes) {
    std::vector<int> parent(nodes.size(), -1);
    for (size_t i = 0; i < nodes.size(); ++i) {
        const Value *children = nodes.at(i)->get("children");
        for (size_t c = 0; children && c < children->size(); ++c) {
            const int child = children->at(c)->integer();
            if (child >= 0 && child < static_cast<int>(parent.size())) parent[child] = static_cast<int>(i);
        }
    }
    std::vector<M4> world;
    for (size_t i = 0; i < nodes.size(); ++i) {
        M4 m = local_of(*nodes.at(i));
        int up = parent[i];
        for (int depth = 0; up >= 0 && depth < kMaxDepth; up = parent[up], ++depth) m = m4_mul(local_of(*nodes.at(up)), m);
        world.push_back(m);
    }
    return world;
}

daimodel::V3 apply(const M4 &m, const dai_vec3 &v, float w) {
    return daiblock::v3(m.m[0] * v.x + m.m[4] * v.y + m.m[8] * v.z + m.m[12] * w,
                        m.m[1] * v.x + m.m[5] * v.y + m.m[9] * v.z + m.m[13] * w,
                        m.m[2] * v.x + m.m[6] * v.y + m.m[10] * v.z + m.m[14] * w);
}

bool is_identity(const M4 &m) {
    const M4 one = m4_identity();
    return std::memcmp(m.m, one.m, sizeof(m.m)) == 0;
}

bool read_part(Loader &ld, const Value &prim, const M4 &world, Part &part) {
    Geometry g;
    if (!read_geometry(ld, &prim, g)) return false;
    /* A skinned source is in model space already; its node does not place it. */
    const bool skinned = prim.get("attributes")->get("JOINTS_0") != nullptr;
    const M4 placed = skinned ? m4_identity() : world;
    part.moved = !is_identity(placed);
    for (const dai_vertex &v : g.vertices) {
        part.pos.push_back(apply(placed, v.position, 1));
        part.nrm.push_back(daiblock::normalise(apply(placed, v.normal, 0)));
    }
    part.indices = g.indices;
    return true;
}

} // namespace

bool read_parts(glbfile::File &f, std::vector<Part> &out, std::string *err) {
    char why[256] = { 0 };
    Loader ld;
    ld.root = f.doc.root();
    ld.buffers = { f.bin };
    ld.err = why;
    ld.err_len = sizeof(why);
    const Value *nodes = ld.root->get("nodes"), *meshes = ld.root->get("meshes");
    if (!nodes || !meshes) { *err = "the file holds no meshes"; return false; }
    const std::vector<M4> world = world_matrices(*nodes);
    for (size_t n = 0; n < nodes->size(); ++n) {
        const int mesh = nodes->at(n)->int_at("mesh", -1);
        const Value *m = mesh >= 0 ? meshes->at(static_cast<size_t>(mesh)) : nullptr;
        const Value *prims = m ? m->get("primitives") : nullptr;
        for (size_t p = 0; prims && p < prims->size(); ++p) {
            if (!has_triangles(prims->at(p))) continue;
            Part part;
            part.node = static_cast<int>(n);
            part.mesh = mesh;
            part.primitive = static_cast<int>(p);
            if (!read_part(ld, *prims->at(p), world[n], part)) { *err = why; return false; }
            out.push_back(std::move(part));
        }
    }
    if (out.empty()) { *err = "the file holds no triangles"; return false; }
    return true;
}

} // namespace autorig
} // namespace daimotion
