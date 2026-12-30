// Model -> glTF: skeleton, skinned meshes with their levels of detail,
// textures and clips, all in one file.
#include "asset.hpp"
#include "levels.hpp"
#include "../motion/clip_extras.hpp"

#include "dai_gltf_scene.hpp"
#include "dai_png.hpp"

#include <algorithm>
#include <memory>

namespace daimodel {

namespace {

/* Vertex and index storage that outlives the scene being written. */
struct Buffers {
    std::vector<std::unique_ptr<std::vector<dai_vertex>>> vertices;
};

std::vector<dai_vertex> to_vertices(const TriMesh &m) {
    std::vector<dai_vertex> out(m.pos.size());
    for (size_t i = 0; i < m.pos.size(); ++i) {
        dai_vertex &v = out[i];
        v = dai_vertex{};
        v.position = dai_vec3{ float(m.pos[i].x), float(m.pos[i].y), float(m.pos[i].z) };
        v.normal = dai_vec3{ float(m.nrm[i].x), float(m.nrm[i].y), float(m.nrm[i].z) };
        if (!m.uv.empty()) { v.u = m.uv[i][0]; v.v = m.uv[i][1]; }
        if (!m.skin.empty())
            for (int k = 0; k < 4; ++k) { v.joints[k] = m.skin[i].joint[k]; v.weights[k] = m.skin[i].weight[k]; }
    }
    return out;
}

int add_image(daigltf::Scene &scene, const std::vector<uint8_t> &rgba, int size, bool alpha = false) {
    if (rgba.empty()) return -1;
    scene.images.push_back(alpha ? daiimg::encode_png_rgba(rgba.data(), size, size)
                                 : daiimg::encode_png_rgb(rgba.data(), size, size));
    return static_cast<int>(scene.images.size()) - 1;
}

int add_material(daigltf::Scene &scene, const Surface &s) {
    daigltf::Material m;
    m.name = s.name;
    m.roughness = static_cast<float>(s.roughness);
    m.metallic = static_cast<float>(s.metallic);
    m.transparency = static_cast<float>(s.transparency);
    m.thickness = static_cast<float>(s.thickness);
    m.refraction = static_cast<float>(s.refraction);
    m.translucency = static_cast<float>(s.translucency);
    m.emissive[0] = float(s.emissive.x);
    m.emissive[1] = float(s.emissive.y);
    m.emissive[2] = float(s.emissive.z);
    m.base_image = add_image(scene, s.maps.base, s.maps.size, s.cutoff > 0);
    m.alpha_cutoff = static_cast<float>(s.cutoff);
    m.charred = static_cast<float>(s.charred);
    m.embers = static_cast<float>(s.embers);
    m.nature = static_cast<int>(s.nature);
    m.moisture = static_cast<float>(s.moisture);
    m.orm_image = add_image(scene, s.maps.orm, s.maps.size, s.charred > 0);
    m.normal_image = add_image(scene, s.maps.normal, s.maps.size);
    m.emissive_image = add_image(scene, s.maps.emissive, s.maps.size);
    if (m.emissive_image >= 0) m.emissive[0] = m.emissive[1] = m.emissive[2] = 1;
    scene.materials.push_back(m);
    return static_cast<int>(scene.materials.size()) - 1;
}

/* Joint nodes come first, so a joint's index is its node index. */
void add_skeleton(daigltf::Scene &scene, const Skeleton &sk) {
    daigltf::Skin skin;
    for (size_t i = 0; i < sk.joints.size(); ++i) {
        const Joint &j = sk.joints[i];
        const V3 local = j.parent >= 0 ? sub(j.pos, sk.joints[j.parent].pos) : j.pos;
        daigltf::Node node;
        node.name = j.name;
        node.parent = j.parent;
        node.translation[0] = float(local.x);
        node.translation[1] = float(local.y);
        node.translation[2] = float(local.z);
        scene.nodes.push_back(node);
        skin.joints.push_back(static_cast<int>(i));
        const float inverse[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0,
                                    float(-j.pos.x), float(-j.pos.y), float(-j.pos.z), 1 };
        skin.inverse_bind.insert(skin.inverse_bind.end(), inverse, inverse + 16);
    }
    scene.skins.push_back(skin);
}

/* Every shape some surface has: all primitives of a mesh list the same ones. */
std::vector<std::string> shape_names(const Model &model) {
    std::vector<std::string> out;
    for (const Surface &s : model.surfaces)
        for (const Morph &m : s.mesh.morphs)
            if (std::find(out.begin(), out.end(), m.name) == out.end()) out.push_back(m.name);
    return out;
}

std::vector<daigltf::Shape> to_shapes(const TriMesh &mesh, const std::vector<std::string> &names) {
    std::vector<daigltf::Shape> out(names.size());
    for (const Morph &m : mesh.morphs) {
        const auto place = std::find(names.begin(), names.end(), m.name);
        if (place == names.end()) continue;
        daigltf::Shape &s = out[size_t(place - names.begin())];
        s.vertices = m.at;
        for (const V3 &v : m.move) s.moves.insert(s.moves.end(), { float(v.x), float(v.y), float(v.z) });
        for (const V3 &v : m.turn) s.turns.insert(s.turns.end(), { float(v.x), float(v.y), float(v.z) });
    }
    return out;
}

/* Adds one level as a mesh with a node of its own and returns the node. */
int add_level(daigltf::Scene &scene, const Model &model, const std::vector<Surface> &surfaces,
              const std::vector<int> &materials, Buffers &buffers) {
    daigltf::Mesh mesh;
    mesh.name = model.name;
    mesh.shape_names = shape_names(model);
    for (size_t i = 0; i < surfaces.size(); ++i) {
        const Surface &s = surfaces[i];
        buffers.vertices.emplace_back(new std::vector<dai_vertex>(to_vertices(s.mesh)));
        daigltf::Primitive p;
        p.vertices = buffers.vertices.back()->data();
        p.vertex_count = static_cast<uint32_t>(s.mesh.pos.size());
        p.indices = s.mesh.idx.data();
        p.index_count = static_cast<uint32_t>(s.mesh.idx.size());
        p.material = materials[i];
        p.uv = !s.mesh.uv.empty();
        p.skinned = !s.mesh.skin.empty() && !model.skeleton.empty();
        p.shapes = to_shapes(s.mesh, mesh.shape_names);
        mesh.primitives.push_back(p);
    }
    daigltf::Node node;
    node.name = model.name;
    node.mesh = static_cast<int>(scene.meshes.size());
    node.skin = model.skeleton.empty() ? -1 : 0;
    scene.meshes.push_back(mesh);
    scene.nodes.push_back(node);
    return static_cast<int>(scene.nodes.size()) - 1;
}

/* Returns the node of the full model. */
int add_surfaces(daigltf::Scene &scene, const Model &model, Buffers &buffers) {
    std::vector<int> materials;
    for (const Surface &s : model.surfaces) materials.push_back(add_material(scene, s));
    const int full = add_level(scene, model, model.surfaces, materials, buffers);
    for (const Level &level : model.lods) {
        const int node = add_level(scene, model, level.surfaces, materials, buffers);
        scene.nodes[full].lods.push_back(node);
        scene.nodes[full].lod_screen.push_back(static_cast<float>(level.step.screen));
    }
    return full;
}

float value_at(const FaceTrack &t, float time) {
    const size_t after = size_t(std::upper_bound(t.times.begin(), t.times.end(), time) - t.times.begin());
    if (!after) return t.values.front();
    if (after == t.times.size()) return t.values.back();
    const float share = (time - t.times[after - 1]) / (t.times[after] - t.times[after - 1]);
    return t.values[after - 1] * (1 - share) + t.values[after] * share;
}

/* glTF has one channel for all shapes of a mesh, so they share their times. */
void add_face(const std::vector<FaceTrack> &faces, const std::vector<std::string> &names, int node, daigltf::Animation *out) {
    if (faces.empty() || names.empty()) return;
    daigltf::Channel c;
    c.node = node;
    c.path = 2;
    for (const FaceTrack &t : faces) c.times.insert(c.times.end(), t.times.begin(), t.times.end());
    std::sort(c.times.begin(), c.times.end());
    c.times.erase(std::unique(c.times.begin(), c.times.end()), c.times.end());
    for (float time : c.times)
        for (const std::string &name : names) {
            const auto track = std::find_if(faces.begin(), faces.end(), [&](const FaceTrack &t) { return t.shape == name; });
            c.values.push_back(track == faces.end() ? 0.0f : value_at(*track, time));
        }
    out->channels.push_back(c);
}

void add_clips(daigltf::Scene &scene, const std::vector<Clip> &clips, int node) {
    for (const Clip &clip : clips) {
        daigltf::Animation a;
        a.name = clip.name;
        a.extras = daimotion::clip_extras(clip.loop, clip.speed_x, clip.speed_z, clip.contacts);
        for (const Track &t : clip.tracks) {
            daigltf::Channel c;
            c.node = t.joint;
            c.path = t.rotation ? 1 : 0;
            c.times = t.times;
            c.values = t.values;
            a.channels.push_back(c);
        }
        add_face(clip.faces, scene.meshes[size_t(scene.nodes[size_t(node)].mesh)].shape_names, node, &a);
        scene.animations.push_back(a);
    }
}

} // namespace

bool export_model(const Model &model, const std::string &path, std::string *err) {
    if (model.surfaces.empty()) return fail(err, "the model has no surfaces");
    daigltf::Scene scene;
    Buffers buffers;
    if (!model.skeleton.empty()) add_skeleton(scene, model.skeleton);
    add_clips(scene, model.clips, add_surfaces(scene, model, buffers));
    return daigltf::write_glb(path.c_str(), scene, err);
}

} // namespace daimodel
