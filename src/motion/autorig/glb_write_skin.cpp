#include "glb_skin.hpp"

#include <algorithm>

namespace daimotion {
namespace autorig {

namespace {

using daijson::Json;
using daijson::Value;
using daimodel::Skeleton;
using daimodel::V3;
using daimodel::Weights;

Json without(const Value &object, std::initializer_list<const char *> keys) {
    Json out = Json::object();
    for (const daijson::Member &m : object.members)
        if (std::none_of(keys.begin(), keys.end(), [&](const char *k) { return m.key == k; }))
            out.set(m.key, Json::from(m.value));
    return out;
}

Json three(double x, double y, double z) {
    Json out = Json::array();
    out.push(x).push(y).push(z);
    return out;
}

int add_vectors(glbfile::Growing &g, const std::vector<V3> &v) {
    std::vector<float> values;
    V3 low = v.front(), high = v.front();
    for (const V3 &p : v) {
        values.insert(values.end(), { float(p.x), float(p.y), float(p.z) });
        low = daiblock::v3(std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z));
        high = daiblock::v3(std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z));
    }
    Json bounds = Json::object();
    bounds.set("min", three(float(low.x), float(low.y), float(low.z)))
          .set("max", three(float(high.x), float(high.y), float(high.z)));
    return g.add_raw(values.data(), values.size() * sizeof(float), v.size(), 5126, "VEC3", bounds);
}

/* The primitive as it was, with placed positions and weights added. */
Json skinned_primitive(const Value &prim, const Part &part, const Weights *skin, glbfile::Growing &g) {
    const Value &old = *prim.get("attributes");
    Json attributes = part.moved ? without(old, { "POSITION", "NORMAL", "TANGENT", "JOINTS_0", "WEIGHTS_0" })
                                 : without(old, { "POSITION", "NORMAL", "JOINTS_0", "WEIGHTS_0" });
    std::vector<uint8_t> joints;
    std::vector<float> weights;
    for (size_t i = 0; i < part.pos.size(); ++i)
        for (int k = 0; k < 4; ++k) {
            joints.push_back(skin[i].joint[k]);
            weights.push_back(skin[i].weight[k]);
        }
    attributes.set("POSITION", add_vectors(g, part.pos)).set("NORMAL", add_vectors(g, part.nrm))
              .set("JOINTS_0", g.add_raw(joints.data(), joints.size(), part.pos.size(), 5121, "VEC4"))
              .set("WEIGHTS_0", g.add_raw(weights.data(), weights.size() * sizeof(float), part.pos.size(), 5126, "VEC4"));
    Json out = without(prim, { "attributes" });
    out.set("attributes", attributes);
    return out;
}

struct Scene {
    Json nodes = Json::array(), meshes = Json::array(), roots = Json::array(), skins = Json::array();
    int node_count = 0;
};

void keep_nodes(const Value &root, Scene &s) {
    const Value *nodes = root.get("nodes");
    for (size_t i = 0; i < nodes->size(); ++i, ++s.node_count) s.nodes.push(without(*nodes->at(i), { "mesh", "skin" }));
    const Value *scenes = root.get("scenes");
    const Value *roots = scenes && scenes->size() ? scenes->at(0)->get("nodes") : nullptr;
    for (size_t i = 0; roots && i < roots->size(); ++i) s.roots.push(Json::from(roots->at(i)));
}

void add_skeleton(const Skeleton &skeleton, Scene &s, glbfile::Growing &g) {
    const int first = s.node_count;
    Json joints = Json::array();
    std::vector<float> inverse;
    for (size_t i = 0; i < skeleton.joints.size(); ++i, ++s.node_count) {
        const daimodel::Joint &j = skeleton.joints[i];
        const V3 local = j.parent < 0 ? j.pos : daiblock::sub(j.pos, skeleton.joints[j.parent].pos);
        Json node = Json::object(), children = Json::array();
        node.set("name", j.name).set("translation", three(local.x, local.y, local.z));
        bool any = false;
        for (size_t c = 0; c < skeleton.joints.size(); ++c)
            if (skeleton.joints[c].parent == static_cast<int>(i)) {
                children.push(first + static_cast<int>(c));
                any = true;
            }
        if (any) node.set("children", children);
        s.nodes.push(node);
        joints.push(first + static_cast<int>(i));
        if (j.parent < 0) s.roots.push(first + static_cast<int>(i));
        inverse.insert(inverse.end(), { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                                        float(-j.pos.x), float(-j.pos.y), float(-j.pos.z), 1 });
    }
    Json skin = Json::object();
    skin.set("joints", joints).set("inverseBindMatrices", g.add(inverse, 16));
    s.skins.push(skin);
}

/* One new mesh and node per placed mesh: a mesh used twice gets two sets of weights. */
void add_meshes(const Value &root, const std::vector<Part> &parts, const std::vector<Weights> &skin, Scene &s,
                glbfile::Growing &g) {
    size_t at = 0;
    int mesh_count = 0;
    for (size_t i = 0; i < parts.size();) {
        const Value &mesh = *root.get("meshes")->at(static_cast<size_t>(parts[i].mesh));
        const int node = parts[i].node;
        Json prims = Json::array();
        for (; i < parts.size() && parts[i].node == node; at += parts[i].pos.size(), ++i)
            prims.push(skinned_primitive(*mesh.get("primitives")->at(static_cast<size_t>(parts[i].primitive)), parts[i],
                                         skin.data() + at, g));
        Json copy = without(mesh, { "primitives" });
        copy.set("primitives", prims);
        s.meshes.push(copy);
        Json placed = Json::object();
        placed.set("name", std::string(root.get("nodes")->at(static_cast<size_t>(node))->str_at("name", "mesh")) + "_skin")
              .set("mesh", mesh_count++).set("skin", 0);
        s.nodes.push(placed);
        s.roots.push(s.node_count++);
    }
}

} // namespace

bool write_skinned(glbfile::File &f, const std::vector<Part> &parts, const Skeleton &skeleton,
                   const std::vector<Weights> &skin, const std::string &out, std::string *err) {
    const Value &root = *f.doc.root();
    glbfile::Growing g(f.bin);
    g.keep(root);
    Scene s;
    keep_nodes(root, s);
    add_skeleton(skeleton, s, g);
    add_meshes(root, parts, skin, s, g);
    Json document = without(root, { "nodes", "meshes", "skins", "scenes", "scene", "animations", "buffers",
                                    "bufferViews", "accessors" });
    Json scene = Json::object(), scenes = Json::array(), buffer = Json::object(), buffers = Json::array();
    scene.set("nodes", s.roots);
    scenes.push(scene);
    buffer.set("byteLength", static_cast<unsigned long long>(f.bin.size()));
    buffers.push(buffer);
    document.set("scene", 0).set("scenes", scenes).set("nodes", s.nodes).set("meshes", s.meshes).set("skins", s.skins)
            .set("buffers", buffers).set("bufferViews", g.views).set("accessors", g.accessors);
    if (!glbfile::write(out, document.dump(), f.bin)) { *err = "cannot write " + out; return false; }
    return true;
}

} // namespace autorig
} // namespace daimotion
