#include "model_read.hpp"

#include "model_material.hpp"

#include "../dai_gltf_mesh.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace daiasset {

namespace {

using daimodel::TriMesh;
using daimodel::V3;
using daimodel::v3;

/* What hangs on one root node of the scene. */
struct Root {
    std::string name;
    V3 at;
    std::vector<ModelSurface> surfaces;
    V3 lo, hi;
};

TriMesh &surface_of(std::vector<ModelSurface> &surfaces, int material) {
    for (ModelSurface &s : surfaces) if (s.material == material) return s.mesh;
    surfaces.push_back({ material, TriMesh() });
    return surfaces.back().mesh;
}

/* KHR_texture_transform of the colour picture; all maps of a material share it. */
struct UvTransform {
    double offset[2] = { 0, 0 }, scale[2] = { 1, 1 }, turn = 0;

    UvTransform() = default;
    explicit UvTransform(const Value *material) {
        const Value *t = descend_to(material);
        if (!t) return;
        turn = t->num_at("rotation", 0);
        for (size_t i = 0; i < 2; ++i) {
            if (const Value *v = t->get("offset")) if (v->size() == 2) offset[i] = v->at(i)->num(0);
            if (const Value *v = t->get("scale")) if (v->size() == 2) scale[i] = v->at(i)->num(1);
        }
    }
    daimodel::Uv operator()(float u, float v) const {
        const double x = u * scale[0], y = v * scale[1], c = std::cos(turn), s = std::sin(turn);
        return { { float(offset[0] + c * x + s * y), float(offset[1] - s * x + c * y) } };
    }

private:
    static const Value *descend_to(const Value *v) {
        for (const char *key : { "pbrMetallicRoughness", "baseColorTexture", "extensions", "KHR_texture_transform" })
            v = v ? v->get(key) : nullptr;
        return v;
    }
};

/* Normals go through the inverse transpose, or a squeezed node would tilt them. */
V3 turned(const M4 &inverse, dai_vec3 n) {
    const float *m = inverse.m;
    return daimodel::normalise(v3(m[0] * n.x + m[1] * n.y + m[2] * n.z, m[4] * n.x + m[5] * n.y + m[6] * n.z,
                                  m[8] * n.x + m[9] * n.y + m[10] * n.z));
}

void append(const Geometry &g, const M4 &world, const UvTransform &uv, TriMesh &out) {
    const M4 inverse = m4_invert_affine(world);
    const float *m = world.m;
    const uint32_t first = (uint32_t)out.pos.size();
    for (const dai_vertex &v : g.vertices) {
        const dai_vec3 p = v.position;
        out.pos.push_back(v3(m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                             m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]));
        out.nrm.push_back(turned(inverse, v.normal));
        out.uv.push_back(uv(v.u, v.v));
    }
    const float turn = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) + m[8] * (m[1] * m[6] - m[2] * m[5]);
    for (size_t t = 0; t + 2 < g.indices.size(); t += 3) {
        const uint32_t a = first + g.indices[t], b = first + g.indices[t + 1], c = first + g.indices[t + 2];
        if (turn < 0) out.idx.insert(out.idx.end(), { a, c, b });     /* a mirrored node turns its faces inside out */
        else out.idx.insert(out.idx.end(), { a, b, c });
    }
}

M4 local_matrix(const Value &node) {
    M4 out = m4_identity();
    if (const Value *m = node.get("matrix")) {
        for (size_t i = 0; i < 16 && m->size() == 16; ++i) out.m[i] = (float)m->at(i)->num(0);
        return out;
    }
    float t[3] = { 0, 0, 0 }, r[4] = { 0, 0, 0, 1 }, s[3] = { 1, 1, 1 };
    const auto read = [&](const char *key, float *v, size_t n) {
        const Value *list = node.get(key);
        for (size_t i = 0; list && list->size() == n && i < n; ++i) v[i] = (float)list->at(i)->num(v[i]);
    };
    read("translation", t, 3);
    read("rotation", r, 4);
    read("scale", s, 3);
    return m4_trs(t, r, s);
}

/* `seen` keeps a damaged tree from going in circles. */
bool add_node(Loader &ld, int index, const M4 &parent, std::vector<char> &seen, Root &out) {
    const Value *nodes = ld.root->get("nodes"), *meshes = ld.root->get("meshes"), *materials = ld.root->get("materials");
    const Value *node = nodes ? nodes->at((size_t)index) : nullptr;
    if (!node || seen[(size_t)index]++) return ld.fail("the node tree is damaged at %d", index);
    const M4 world = m4_mul(parent, local_matrix(*node));
    const Value *mesh = meshes ? meshes->at((size_t)node->int_at("mesh", -1)) : nullptr;
    const Value *parts = mesh ? mesh->get("primitives") : nullptr;
    for (size_t i = 0; parts && i < parts->size(); ++i) {
        if (!has_triangles(parts->at(i))) continue;
        Geometry g;
        if (!read_geometry(ld, parts->at(i), g)) return false;
        const int material = parts->at(i)->int_at("material", -1);
        append(g, world, UvTransform(materials ? materials->at((size_t)material) : nullptr), surface_of(out.surfaces, material));
    }
    const Value *children = node->get("children");
    for (size_t i = 0; children && i < children->size(); ++i)
        if (!add_node(ld, children->at(i)->integer(-1), world, seen, out)) return false;
    return true;
}

/* "fern_LOD0" -> "fern", 0. */
int take_level(std::string *name) {
    const size_t at = name->rfind("_LOD");
    if (at == std::string::npos || at + 5 != name->size() || !std::isdigit((unsigned char)name->back())) return 0;
    const int level = name->back() - '0';
    name->resize(at);
    return level;
}

/* The source's own coarser levels are left out: every model gets the same ones. */
bool read_roots(Loader &ld, std::vector<Root> &out) {
    const Value *scenes = ld.root->get("scenes"), *nodes = ld.root->get("nodes");
    const Value *scene = scenes ? scenes->at((size_t)ld.root->int_at("scene", 0)) : nullptr;
    const Value *list = scene ? scene->get("nodes") : nullptr;
    std::vector<char> seen(nodes ? nodes->size() : 0, 0);
    for (size_t i = 0; list && i < list->size(); ++i) {
        const int index = list->at(i)->integer(-1);
        const Value *node = nodes ? nodes->at((size_t)index) : nullptr;
        if (!node) return ld.fail("the scene names node %d, which is missing", index);
        Root root;
        root.name = node->str_at("name");
        if (take_level(&root.name) > 0) continue;
        const M4 at = local_matrix(*node);
        root.at = v3(at.m[12], at.m[13], at.m[14]);
        if (!add_node(ld, index, m4_identity(), seen, root)) return false;
        if (root.surfaces.empty()) continue;
        TriMesh all;
        for (const ModelSurface &s : root.surfaces) all.pos.insert(all.pos.end(), s.mesh.pos.begin(), s.mesh.pos.end());
        daimodel::bounds(all, &root.lo, &root.hi);
        out.push_back(std::move(root));
    }
    return !out.empty() || ld.fail("the glTF shows no triangles%s", "");
}

/* What tells the pieces of a collection apart: "a", "03", "rock01", "small". */
std::string variant_token(const std::string &name) {
    const std::string last = name.substr(name.rfind('_') + 1);
    std::string low = last;
    for (char &c : low) c = (char)std::tolower((unsigned char)c);
    for (const char *size : { "large", "medium", "small", "tall" }) if (low == size) return last;
    const bool letter = low.size() == 1 && std::isalpha((unsigned char)low[0]);
    return letter || (!low.empty() && std::isdigit((unsigned char)low.back())) ? last : "";
}

bool touch(const Root &a, const Root &b) {
    return a.lo.x <= b.hi.x && b.lo.x <= a.hi.x && a.lo.z <= b.hi.z && b.lo.z <= a.hi.z;
}

size_t shared_prefix(const std::vector<Root> &roots) {
    size_t length = roots[0].name.size();
    for (const Root &r : roots) {
        size_t same = 0;
        while (same < length && same < r.name.size() && r.name[same] == roots[0].name[same]) ++same;
        length = same;
    }
    return roots[0].name.rfind('_', length ? length - 1 : 0) + 1;      /* whole words; npos + 1 = 0 */
}

/* Some sources lay a second skin on the first, facing inwards. The engine wants
 * one; of two faces on the same points the one its normals agree with stays. */
void drop_double_faces(TriMesh &m) {
    struct Face { std::array<uint32_t, 3> points; bool agrees; size_t triangle; };
    const std::vector<uint32_t> point = daimodel::point_ids(m);
    std::vector<Face> faces(m.triangle_count());
    for (size_t t = 0; t < faces.size(); ++t) {
        const uint32_t *i = &m.idx[t * 3];
        const V3 normal = daimodel::add(m.nrm[i[0]], daimodel::add(m.nrm[i[1]], m.nrm[i[2]]));
        faces[t] = { { { point[i[0]], point[i[1]], point[i[2]] } }, daimodel::dot(daimodel::face_normal(m, t), normal) > 0, t };
        std::sort(faces[t].points.begin(), faces[t].points.end());
    }
    std::sort(faces.begin(), faces.end(), [](const Face &a, const Face &b) {
        if (a.points != b.points) return a.points < b.points;
        return a.agrees != b.agrees ? a.agrees : a.triangle < b.triangle;
    });
    std::vector<char> keep(faces.size(), 0);
    for (size_t f = 0; f < faces.size(); ++f) keep[faces[f].triangle] = f == 0 || faces[f].points != faces[f - 1].points;
    std::vector<uint32_t> kept;
    for (size_t t = 0; t < keep.size(); ++t)
        if (keep[t]) kept.insert(kept.end(), m.idx.begin() + (long)(t * 3), m.idx.begin() + (long)(t * 3 + 3));
    m.idx.swap(kept);
}

void add_to(ModelObject &object, const Root &root, V3 origin) {
    for (const ModelSurface &s : root.surfaces) {
        TriMesh mesh = s.mesh;
        for (V3 &p : mesh.pos) p = daimodel::sub(p, origin);
        daimodel::append(surface_of(object.surfaces, s.material), mesh);
    }
}

/* A collection stands in a row, every piece at a place of its own. Pieces of
 * one variant that stand in the same place (bark_a, leaves_a) stay together. */
void sort_into_objects(const std::vector<Root> &roots, ImportedModel *out) {
    const bool collection = roots.size() > 1 && std::all_of(roots.begin(), roots.end(), [](const Root &r) {
        return !variant_token(r.name).empty();
    });
    if (!collection) {
        out->objects.resize(1);
        for (const Root &r : roots) add_to(out->objects[0], r, v3(0, 0, 0));
        return;
    }
    const size_t prefix = shared_prefix(roots);
    std::vector<const Root *> first;
    for (const Root &r : roots) {
        size_t i = 0;
        while (i < first.size() && !(variant_token(first[i]->name) == variant_token(r.name) && touch(*first[i], r))) ++i;
        if (i == first.size()) {
            first.push_back(&r);
            out->objects.emplace_back();
            out->objects.back().variant = r.name.substr(prefix);
        }
        add_to(out->objects[i], r, v3(first[i]->at.x, 0, first[i]->at.z));
    }
}

bool open(const ModelFiles &files, Loader &ld, std::string *why) {
    if (!ld.doc.parse((const char *)files.gltf.data(), files.gltf.size(), why)) return false;
    ld.root = ld.doc.root();
    if (!ld.root || ld.root->type != Value::OBJECT) return ld.fail("the glTF is not an object%s", "");
    const Value *buffers = ld.root->get("buffers");
    for (size_t i = 0; buffers && i < buffers->size(); ++i) {
        const auto file = files.files.find(buffers->at(i)->str_at("uri"));
        if (file == files.files.end()) return ld.fail("the glTF names a buffer that did not come along%s", "");
        ld.buffers.push_back(file->second);
    }
    return true;
}

} // namespace

bool read_model(const ModelFiles &files, ImportedModel *out, std::string *why) {
    char error[256] = { 0 };
    Loader ld;
    ld.err = error;
    ld.err_len = sizeof(error);
    std::vector<Root> roots;
    const bool read = open(files, ld, why) && read_model_materials(*ld.root, files, out, why) && read_roots(ld, roots);
    if (error[0]) *why = error;
    if (!read) return false;
    if (ld.root->get("skins") || ld.root->get("animations")) out->warnings.push_back("bones and clips are left out");
    sort_into_objects(roots, out);
    for (ModelObject &object : out->objects)
        for (ModelSurface &s : object.surfaces) drop_double_faces(s.mesh);
    return true;
}

} // namespace daiasset
