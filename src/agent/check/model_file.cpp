#include "model_file.hpp"

#include "../text_file.hpp"

#include "../../dai_gltf_mesh.hpp"

namespace daicheck {
namespace {

using daijson::Value;

M4 local_of(const Value &node) {
    M4 out = m4_identity();
    if (const Value *m = node.get("matrix")) {
        for (int i = 0; i < 16; ++i) out.m[i] = (float)m->at((size_t)i)->num();
        return out;
    }
    float t[3] = { 0, 0, 0 }, q[4] = { 0, 0, 0, 1 }, s[3] = { 1, 1, 1 };
    if (const Value *v = node.get("translation")) for (int i = 0; i < 3; ++i) t[i] = (float)v->at((size_t)i)->num();
    if (const Value *v = node.get("rotation")) for (int i = 0; i < 4; ++i) q[i] = (float)v->at((size_t)i)->num();
    if (const Value *v = node.get("scale")) for (int i = 0; i < 3; ++i) s[i] = (float)v->at((size_t)i)->num(1);
    return m4_trs(t, q, s);
}

V3 moved(const M4 &m, const dai_vec3 &p) {
    return daiblock::v3(m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
                        m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
                        m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]);
}

bool parse_glb(const std::string &bytes, Loader *ld) {
    const uint8_t *file = (const uint8_t *)bytes.data();
    if (bytes.size() < 20 || std::memcmp(file, "glTF", 4)) return false;
    const char *json = nullptr;
    size_t json_len = 0, pos = 12;
    while (pos + 8 <= bytes.size()) {
        uint32_t length, type;
        std::memcpy(&length, file + pos, 4);
        std::memcpy(&type, file + pos + 4, 4);
        if (pos + 8 + length > bytes.size()) return false;
        if (type == 0x4E4F534A) { json = (const char *)file + pos + 8; json_len = length; }
        if (type == 0x004E4942) ld->buffers.emplace_back(file + pos + 8, file + pos + 8 + length);
        pos += 8 + length + ((4 - (length & 3)) & 3);
    }
    std::string error;
    if (!json || !ld->doc.parse(json, json_len, &error)) return false;
    ld->root = ld->doc.root();
    return ld->root != nullptr;
}

class Reader {
public:
    Reader(Loader &ld, const std::string &pick, ModelFile *out) : ld_(ld), lods_(*ld.root), pick_(pick), out_(out) {}

    void read() {
        const Value *nodes = ld_.root->get("nodes");
        if (!nodes) return;
        skin_bases();
        std::vector<bool> child(nodes->size(), false);
        for (size_t i = 0; i < nodes->size(); ++i)
            if (const Value *c = nodes->at(i)->get("children"))
                for (size_t k = 0; k < c->size(); ++k)
                    if ((size_t)c->at(k)->integer(-1) < child.size()) child[(size_t)c->at(k)->integer(-1)] = true;
        for (size_t i = 0; i < nodes->size(); ++i)
            if (!child[i]) walk(i, m4_identity(), false, 0);
    }

private:
    void skin_bases() {
        const Value *skins = ld_.root->get("skins"), *nodes = ld_.root->get("nodes");
        for (size_t s = 0; skins && s < skins->size(); ++s) {
            bases_.push_back((int)out_->joint_names.size());
            const Value *joints = skins->at(s)->get("joints");
            for (size_t j = 0; joints && j < joints->size(); ++j) {
                const Value *node = nodes->at((size_t)joints->at(j)->integer(0));
                out_->joint_names.push_back(node ? node->str_at("name", "") : "");
            }
        }
    }

    void walk(size_t index, const M4 &parent, bool picked, int depth) {
        const Value *node = ld_.root->get("nodes")->at(index);
        if (!node || depth > 256) return;
        const M4 world = m4_mul(parent, local_of(*node));
        picked = picked || pick_ == node->str_at("name", "");
        const int mesh = node->int_at("mesh", -1);
        if (mesh >= 0 && !lods_.is_level_mesh((size_t)mesh)) add_mesh(mesh, world, node->int_at("skin", -1), picked);
        if (const Value *c = node->get("children"))
            for (size_t k = 0; k < c->size(); ++k) walk((size_t)c->at(k)->integer(-1), world, picked, depth + 1);
    }

    std::string material_name(int index) const {
        const Value *list = ld_.root->get("materials");
        const Value *m = list && index >= 0 ? list->at((size_t)index) : nullptr;
        return m ? m->str_at("name", "") : "";
    }

    void add_mesh(int mesh, const M4 &world, int skin, bool picked) {
        const Value *m = ld_.root->get("meshes")->at((size_t)mesh);
        const Value *list = m ? m->get("primitives") : nullptr;
        for (size_t p = 0; list && p < list->size(); ++p) {
            const std::string material = material_name(list->at(p)->int_at("material", -1));
            if (!pick_.empty() && !picked && material != pick_ && pick_ != m->str_at("name", "")) continue;
            Geometry g;
            if (!has_triangles(list->at(p)) || !read_geometry(ld_, list->at(p), g)) continue;
            out_->parts.push_back(part_of(g, material, world, skin));
        }
    }

    ModelPart part_of(const Geometry &g, const std::string &material, const M4 &world, int skin) const {
        const bool skinned = skin >= 0 && (size_t)skin < bases_.size();
        const M4 place = skinned ? m4_identity() : world;
        ModelPart part;
        part.material = material;
        part.mesh.idx = g.indices;
        part.mesh.pos.reserve(g.vertices.size());
        for (const dai_vertex &v : g.vertices) {
            part.mesh.pos.push_back(moved(place, v.position));
            for (int k = 0; skinned && k < 4; ++k) {
                part.joints.push_back(bases_[(size_t)skin] + v.joints[k]);
                part.weights.push_back(v.weights[k]);
            }
        }
        return part;
    }

    Loader &ld_;
    const LodTable lods_;
    const std::string pick_;
    ModelFile *out_;
    std::vector<int> bases_;
};

}  // namespace

bool read_model(const std::string &path, ModelFile *out) {
    const size_t hash = path.find('#');
    std::string bytes;
    if (!daiagent::read_text(path.substr(0, hash), &bytes)) return false;
    Loader ld;
    if (!parse_glb(bytes, &ld)) return false;
    Reader(ld, hash == std::string::npos ? "" : path.substr(hash + 1), out).read();
    return !out->parts.empty();
}

}  // namespace daicheck
