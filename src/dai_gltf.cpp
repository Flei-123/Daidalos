#include "dai_gltf_scene.hpp"
#include "dai_gltf_mesh.hpp"
#include "dai_gltf_morphs.hpp"
#include "dai_material.h"
#include "dai_gltf_shape.hpp"
#include "dai_gltf_reach.hpp"
#include <algorithm>

// ---------------------------------------------------------------- model

// Everything below the drawable nodes: the hierarchy has to survive the import
// or animation is impossible - you cannot pose a scene you flattened away.
struct RawNode {
    float t[3] = { 0, 0, 0 };
    float r[4] = { 0, 0, 0, 1 };
    float s[3] = { 1, 1, 1 };
    int mesh = -1, skin = -1;
    std::string name;
    std::vector<int> children;
    bool has_matrix = false;
    M4 matrix{};
};

struct Skin {
    std::vector<int> joints;          // node indices
    std::vector<M4>  inverse_bind;
    uint32_t offset = 0;              // where this skin's matrices start
};

struct Channel {
    int node = -1;
    int path = 0;                     // 0 = translation, 1 = rotation, 2 = scale
    int interpolation = 0;            // 0 = linear, 1 = step, 2 = cubic spline
    std::vector<float> times;
    std::vector<float> values;        // 3 or 4 floats per key (x3 for cubic)
};

struct Animation {
    std::string name;
    float duration = 0.0f;
    std::vector<Channel> channels;
    std::vector<FaceTrack> faces;
    bool  loops = true;                 // extras of a clip, see motion/clip_extras.hpp
    float speed[2] = { 0, 0 };
    std::vector<uint8_t> contacts;
};

static const float SMOOTHEST = 0.02f;   /* roughness, as in a .daimat */

// A clip made to run once holds its last frame instead of starting over.
static float time_in_clip(const Animation &a, float time) {
    if (a.duration <= 0.0f) return 0.0f;
    if (!a.loops) return std::min(std::max(time, 0.0f), a.duration);
    const float t = fmodf(time, a.duration);
    return t < 0.0f ? t + a.duration : t;
}

static void read_gait(const Value &animation, Animation *out) {
    const Value *extras = animation.get("extras");
    if (!extras) return;
    if (const Value *loop = extras->get("loop")) out->loops = loop->boolean;
    if (const Value *speed = extras->get("speed"))
        for (size_t i = 0; i < 2 && i < speed->size(); ++i) out->speed[i] = (float)speed->at(i)->num(0);
    const std::string contacts = extras->str_at("contacts", "");
    for (char c : contacts) out->contacts.push_back((uint8_t)((c - '0') & 3));
}

// Glass comes as either of two: blended with an alpha below 1, or as light that
// is transmitted.
static float transparency_of(const Value &material) {
    if (const Value *extensions = material.get("extensions"))
        if (const Value *glass = extensions->get("KHR_materials_transmission"))
            return (float)glass->num_at("transmissionFactor", 0.0);
    if (std::strcmp(material.str_at("alphaMode", "OPAQUE"), "BLEND") != 0) return 0.0f;
    const Value *pbr = material.get("pbrMetallicRoughness");
    const Value *color = pbr ? pbr->get("baseColorFactor") : nullptr;
    return color && color->size() > 3 ? 1.0f - (float)color->at(3)->num(1) : 0.0f;
}

static float translucency_of(const Value &material) {
    const Value *extensions = material.get("extensions");
    const Value *leaf = extensions ? extensions->get("KHR_materials_diffuse_transmission") : nullptr;
    return leaf ? (float)leaf->num_at("diffuseTransmissionFactor", 0.0) : 0.0f;
}

// How thick the glass is and how it bends light. What it swallows on the way is
// given per distance there and per centimetre here.
static void read_volume(const Value &material, dai_material_desc *d) {
    const Value *extensions = material.get("extensions");
    if (!extensions || d->transparency <= 0) return;
    if (const Value *ior = extensions->get("KHR_materials_ior")) d->refraction = (float)ior->num_at("ior", DAI_REFRACTION_GLASS);
    const Value *volume = extensions->get("KHR_materials_volume");
    if (!volume) return;
    d->thickness = (float)volume->num_at("thicknessFactor", 0.0);
    const Value *color = volume->get("attenuationColor");
    const float distance = (float)volume->num_at("attenuationDistance", 0.0);
    if (!color || distance <= 0) return;
    float *const base[] = { &d->base_color.x, &d->base_color.y, &d->base_color.z };
    for (size_t i = 0; i < 3; ++i) *base[i] *= std::pow((float)color->at(i)->num(1), 0.01f / distance);
}

// No extension knows burnt wood or skin; `extras` is where glTF leaves room for one's own.
static void read_extras(const Value &material, dai_material_desc *d) {
    const Value *extras = material.get("extras");
    if (!extras) return;
    d->charred = (float)extras->num_at("charred", 0.0);
    d->embers = (float)extras->num_at("embers", 0.0);
    d->moisture = (float)extras->num_at("moisture", 0.0);
    const std::string nature = extras->str_at("nature", "");
    for (int i = 1; i < daigltf::NATURE_COUNT; ++i) if (nature == daigltf::NATURE_NAMES[i]) d->nature = i;
}

struct dai_model {
    // Everything this import created inside the renderer. Nothing else uses
    // these handles, so the model can give them all back - which is what
    // dai_model_release does and what a hot reload needs to not leak.
    std::vector<dai_mesh>     owned_meshes;
    std::vector<dai_texture>  owned_textures;
    std::vector<dai_material> owned_materials;

    std::vector<dai_model_node> nodes;      // drawable pieces
    std::vector<int> node_of_draw;          // which RawNode each piece came from
    std::vector<int> skin_of_draw;          // and which skin, -1 for rigid
    std::vector<std::string> surface_of_draw;   // the name of its material
    std::vector<RawNode> raw;
    std::vector<Skin> skins;
    std::vector<Animation> anims;
    std::vector<std::string> shapes;        // what its faces can be pushed into
    std::vector<M4> world;                  // scratch, one per raw node
    std::vector<daigltf::Reach> reach;      // one per joint matrix
    dai_model_info info{};
};

namespace {

struct Prim {
    dai_mesh     mesh;
    dai_material material;
    std::string  surface;               // name of the material
    uint32_t     tris, verts;
    float        lo[3], hi[3];   // local AABB, for real bounds
    std::vector<daigltf::Reach> reach;  // of the joints of its skin
    daigltf::UvAxes uv;
};

void measure(const Geometry &g, Prim &out) {
    for (int k = 0; k < 3; ++k) { out.lo[k] = 1e30f; out.hi[k] = -1e30f; }
    for (const dai_vertex &v : g.vertices) {
        const float q[3] = { v.position.x, v.position.y, v.position.z };
        for (int k = 0; k < 3; ++k) { out.lo[k] = fminf(out.lo[k], q[k]); out.hi[k] = fmaxf(out.hi[k], q[k]); }
    }
    out.tris = (uint32_t)(g.indices.size() / 3);
    out.verts = (uint32_t)g.vertices.size();
    out.reach = daigltf::reach_of(g.vertices);
    out.uv = daigltf::uv_axes(g.vertices.data(), g.indices.data(), g.indices.size());
}

// Primitive `slot` of a mesh, together with the same primitive of its coarser
// versions.
bool load_primitive(Loader &ld, const Value &meshes, const std::vector<LodTable::Level> &coarser, size_t slot,
                    const Value &prim, const std::vector<int> &shapes, Prim &out) {
    Geometry geometry[DAI_MAX_LOD_LEVELS];
    dai_mesh_lod_level levels[DAI_MAX_LOD_LEVELS] = {};
    const Value *sources[DAI_MAX_LOD_LEVELS] = {};
    uint32_t count = 0;
    auto add = [&](const Value &source, float screen_size) {
        Geometry &g = geometry[count];
        sources[count] = &source;
        if (!read_geometry(ld, &source, g)) return false;
        levels[count++] = { g.vertices.data(), (uint32_t)g.vertices.size(), g.indices.data(),
                            (uint32_t)g.indices.size(), screen_size };
        return true;
    };
    if (!add(prim, 0.0f)) return false;
    for (const LodTable::Level &level : coarser) {
        const Value *list = meshes.at((size_t)level.mesh)->get("primitives");
        const Value *source = list ? list->at(slot) : nullptr;
        if (!has_triangles(source)) break;
        if (!add(*source, level.screen_size)) return false;
    }
    measure(geometry[0], out);
    out.mesh = dai_render_mesh_create_lods(ld.r, levels, count);
    for (uint32_t i = 0; i < count; ++i)
        if (!give_shapes(ld, out.mesh, i, *sources[i], geometry[i].vertices.size(), shapes)) return false;
    return true;
}

} // namespace

extern "C" {

dai_model *dai_gltf_load_memory(dai_renderer *r, const void *data, size_t size,
                                dai_gltf_read_fn sidecar, void *user,
                                char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_model * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    if (!r || !data || !size) return bail("no renderer or no bytes");

    // A view, not a copy: the caller owns the bytes for the duration of the
    // call, which is exactly what an asset cache wants to hear.
    struct { const uint8_t *p; size_t n;
             size_t size() const { return n; } const uint8_t *data() const { return p; } }
        file{ (const uint8_t *)data, size };

    // Collected while importing, moved into the model once it exists.
    std::vector<dai_mesh>     owned_meshes;
    std::vector<dai_texture>  owned_textures;
    std::vector<dai_material> owned_materials;

    Loader ld;
    ld.r = r; ld.err = err; ld.err_len = err_len;
    ld.sidecar = sidecar; ld.sidecar_user = user;

    const char *json_text = nullptr;
    size_t json_len = 0;

    if (file.size() > 12 && !std::memcmp(file.data(), "glTF", 4)) {
        // GLB container: 12 byte header, then chunks (length, type, payload)
        uint32_t total; std::memcpy(&total, file.data() + 8, 4);
        size_t pos = 12;
        while (pos + 8 <= file.size()) {
            uint32_t clen, ctype;
            std::memcpy(&clen, file.data() + pos, 4);
            std::memcpy(&ctype, file.data() + pos + 4, 4);
            const uint8_t *payload = file.data() + pos + 8;
            if (pos + 8 + clen > file.size()) return bail("truncated GLB chunk");
            if (ctype == 0x4E4F534A) { json_text = (const char *)payload; json_len = clen; }
            else if (ctype == 0x004E4942) { ld.glb_bin = payload; ld.glb_bin_size = clen; }
            pos += 8 + clen + ((4 - (clen & 3)) & 3);
        }
        if (!json_text) return bail("GLB without a JSON chunk");
    } else {
        json_text = (const char *)file.data();
        json_len = file.size();
    }

    std::string jerr;
    if (!ld.doc.parse(json_text, json_len, &jerr)) {
        if (err && err_len) std::snprintf(err, err_len, "%s", jerr.c_str());
        return nullptr;
    }
    ld.root = ld.doc.root();
    if (!ld.root || ld.root->type != Value::OBJECT) return bail("glTF root is not an object");

    // ---- buffers
    if (const Value *bufs = ld.root->get("buffers")) {
        for (size_t i = 0; i < bufs->size(); ++i) {
            const Value *b = bufs->at(i);
            std::vector<uint8_t> data;
            const char *uri = b->str_at("uri", "");
            if (!uri[0]) {
                if (!ld.glb_bin) return bail("buffer without uri and no GLB binary chunk");
                data.assign(ld.glb_bin, ld.glb_bin + ld.glb_bin_size);
            } else if (!std::strncmp(uri, "data:", 5)) {
                const char *comma = std::strchr(uri, ',');
                if (!comma) return bail("malformed data uri");
                base64_decode(comma + 1, std::strlen(comma + 1), data);
            } else {
                if (!ld.read_ref(uri_decode(uri), data))
                    return bail("cannot read external buffer");
            }
            ld.buffers.push_back(std::move(data));
        }
    }

    // ---- textures, cached per (image, colour space): the same image can be
    //      a base colour map (sRGB) and an ORM map (linear) in one file
    std::unordered_map<uint64_t, dai_texture> tex_cache;
    auto load_texture = [&](int tex_index, dai_texture_use use) -> dai_texture {
        if (tex_index < 0) return 0;
        const Value *texs = ld.root->get("textures");
        const Value *t = texs ? texs->at((size_t)tex_index) : nullptr;
        if (!t) return 0;
        int img_index = t->int_at("source", -1);
        if (img_index < 0) return 0;
        uint64_t key = ((uint64_t)img_index << 8) | (uint64_t)use;
        auto it = tex_cache.find(key);
        if (it != tex_cache.end()) return it->second;

        const Value *imgs = ld.root->get("images");
        const Value *im = imgs ? imgs->at((size_t)img_index) : nullptr;
        if (!im) return 0;

        std::vector<uint8_t> bytes;
        const char *uri = im->str_at("uri", "");
        if (uri[0] && std::strncmp(uri, "data:", 5)) {
            if (!ld.read_ref(uri_decode(uri), bytes)) return 0;
        } else if (uri[0]) {
            const char *comma = std::strchr(uri, ',');
            if (!comma) return 0;
            base64_decode(comma + 1, std::strlen(comma + 1), bytes);
        } else {
            int view = im->int_at("bufferView", -1);
            size_t size = 0;
            const uint8_t *p = ld.view_data(view, &size, nullptr);
            if (!p) return 0;
            bytes.assign(p, p + size);
        }

        // KTX2 is legal in glTF but not decoded here; the white default keeps the
        // material usable instead of failing the load.
        dai_texture tex = dai_render_texture_load_memory(r, bytes.data(), bytes.size(), use);
        tex_cache[key] = tex;
        if (tex) owned_textures.push_back(tex);
        return tex;
    };

    // ---- materials
    std::vector<dai_material> materials;
    if (const Value *mats = ld.root->get("materials")) {
        for (size_t i = 0; i < mats->size(); ++i) {
            const Value *m = mats->at(i);
            dai_material_desc d = dai_material_desc_default();
            std::string name = m->str_at("name", "");
            if (!name.empty()) d.name = name.c_str();

            if (const Value *pbr = m->get("pbrMetallicRoughness")) {
                if (const Value *bc = pbr->get("baseColorFactor")) {
                    d.base_color = { (float)bc->at(0)->num(1), (float)bc->at(1)->num(1), (float)bc->at(2)->num(1) };
                }
                d.metallic = (float)pbr->num_at("metallicFactor", 1.0);
                /* the renderer reads 0 as "not given", which would frost the clearest glass */
                d.roughness = std::max((float)pbr->num_at("roughnessFactor", 1.0), SMOOTHEST);
                if (const Value *t = pbr->get("baseColorTexture"))
                    d.base_color_tex = load_texture(t->int_at("index", -1), DAI_TEXTURE_COLOR_MAP);
                if (const Value *t = pbr->get("metallicRoughnessTexture"))
                    d.orm_tex = load_texture(t->int_at("index", -1), DAI_TEXTURE_DATA_MAP);
            }
            if (const Value *t = m->get("normalTexture")) {
                d.normal_tex = load_texture(t->int_at("index", -1), DAI_TEXTURE_NORMAL_MAP);
                d.normal_strength = (float)t->num_at("scale", 1.0);
            }
            /* without an occlusionTexture the red of the roughness map means nothing */
            d.occlusion = 0.0f;
            if (const Value *t = m->get("occlusionTexture")) {
                dai_texture occ = load_texture(t->int_at("index", -1), DAI_TEXTURE_DATA_MAP);
                if (!d.orm_tex) d.orm_tex = occ;           // glTF packs AO in R of the same map
                d.occlusion = (float)t->num_at("strength", 1.0);
            }
            if (const Value *e = m->get("emissiveFactor"))
                d.emissive = { (float)e->at(0)->num(0), (float)e->at(1)->num(0), (float)e->at(2)->num(0) };
            if (const Value *t = m->get("emissiveTexture"))
                d.emissive_tex = load_texture(t->int_at("index", -1), DAI_TEXTURE_COLOR_MAP);
            if (!std::strcmp(m->str_at("alphaMode", "OPAQUE"), "MASK"))
                d.alpha_cutoff = (float)m->num_at("alphaCutoff", 0.5);
            d.transparency = transparency_of(*m);
            read_volume(*m, &d);
            d.translucency = translucency_of(*m);
            read_extras(*m, &d);

            dai_material created = dai_render_material_create(r, &d);
            materials.push_back(created);
            if (created) owned_materials.push_back(created);
        }
    }

    // ---- meshes: one renderer mesh per primitive
    const LodTable lods(*ld.root);
    std::vector<std::vector<Prim>> mesh_prims;
    std::vector<std::string> shape_names;
    std::vector<std::vector<int>> mesh_shapes;
    uint32_t total_tris = 0, total_verts = 0;
    if (const Value *meshes = ld.root->get("meshes")) {
        for (size_t i = 0; i < meshes->size(); ++i) {
            std::vector<Prim> prims;
            mesh_shapes.push_back(shapes_of_mesh(meshes->at(i), shape_names));
            const Value *plist = lods.is_level_mesh(i) ? nullptr : meshes->at(i)->get("primitives");
            for (size_t p = 0; plist && p < plist->size(); ++p) {
                if (!has_triangles(plist->at(p))) continue;
                Prim pr{};
                if (!load_primitive(ld, *meshes, lods.levels(i), p, *plist->at(p), mesh_shapes.back(), pr)) return nullptr;
                if (pr.mesh >= DAI_MESH_BUILTIN_COUNT) owned_meshes.push_back(pr.mesh);
                int mat = plist->at(p)->int_at("material", -1);
                pr.material = (mat >= 0 && (size_t)mat < materials.size()) ? materials[(size_t)mat] : 0;
                if (pr.material) pr.surface = ld.root->get("materials")->at((size_t)mat)->str_at("name", "");
                total_tris += pr.tris;
                total_verts += pr.verts;
                prims.push_back(pr);
            }
            mesh_prims.push_back(std::move(prims));
        }
    }

    // ---- nodes, flattened to world space
    dai_model *model = new dai_model();

    // raw hierarchy first: animation needs it, and the flattening below only
    // produces the initial pose
    if (const Value *nlist = ld.root->get("nodes")) {
        model->raw.resize(nlist->size());
        for (size_t i = 0; i < nlist->size(); ++i) {
            const Value *n = nlist->at(i);
            RawNode &rn = model->raw[i];
            rn.name = n->str_at("name", "");
            rn.mesh = n->int_at("mesh", -1);
            rn.skin = n->int_at("skin", -1);
            if (const Value *m = n->get("matrix")) {
                rn.has_matrix = true;
                for (int k = 0; k < 16; ++k) rn.matrix.m[k] = (float)m->at((size_t)k)->num(0);
            } else {
                if (const Value *v = n->get("translation")) for (int k = 0; k < 3; ++k) rn.t[k] = (float)v->at((size_t)k)->num(0);
                if (const Value *v = n->get("rotation")) for (int k = 0; k < 4; ++k) rn.r[k] = (float)v->at((size_t)k)->num(k == 3 ? 1 : 0);
                if (const Value *v = n->get("scale")) for (int k = 0; k < 3; ++k) rn.s[k] = (float)v->at((size_t)k)->num(1);
            }
            if (const Value *ch = n->get("children"))
                for (size_t k = 0; k < ch->size(); ++k) rn.children.push_back(ch->at(k)->integer(-1));
        }
    }

    // ---- skins
    if (const Value *skins = ld.root->get("skins")) {
        uint32_t offset = 0;
        for (size_t i = 0; i < skins->size(); ++i) {
            const Value *sk = skins->at(i);
            Skin s{};
            if (const Value *j = sk->get("joints"))
                for (size_t k = 0; k < j->size(); ++k) s.joints.push_back(j->at(k)->integer(-1));
            int ibm = sk->int_at("inverseBindMatrices", -1);
            s.inverse_bind.resize(s.joints.size());
            for (M4 &m : s.inverse_bind) m = m4_identity();
            if (ibm >= 0) {
                std::vector<float> raw16;
                size_t count = 0;
                if (ld.read_accessor_float(ibm, 16, raw16, &count)) {
                    for (size_t k = 0; k < s.joints.size() && k < count; ++k)
                        for (int e = 0; e < 16; ++e) s.inverse_bind[k].m[e] = raw16[k * 16 + (size_t)e];
                }
            }
            s.offset = offset;
            offset += (uint32_t)s.joints.size();
            model->skins.push_back(std::move(s));
        }
        model->info.joints = offset;
        model->reach.resize(offset);
    }

    // ---- animations
    if (const Value *anims = ld.root->get("animations")) {
        for (size_t i = 0; i < anims->size(); ++i) {
            const Value *a = anims->at(i);
            Animation an;
            an.name = a->str_at("name", "");
            read_gait(*a, &an);
            const Value *samplers = a->get("samplers");
            const Value *channels = a->get("channels");
            for (size_t c = 0; channels && c < channels->size(); ++c) {
                const Value *ch = channels->at(c);
                const Value *target = ch->get("target");
                if (!target) continue;
                Channel out;
                out.node = target->int_at("node", -1);
                std::string path = target->str_at("path", "");
                if (path == "translation") out.path = 0;
                else if (path == "rotation") out.path = 1;
                else if (path == "scale") out.path = 2;
                else if (path != "weights") continue;
                int si = ch->int_at("sampler", -1);
                const Value *sm = samplers ? samplers->at((size_t)si) : nullptr;
                if (!sm) continue;
                if (path == "weights") {
                    const int mesh = out.node >= 0 && (size_t)out.node < model->raw.size() ? model->raw[(size_t)out.node].mesh : -1;
                    FaceTrack face;
                    if (mesh < 0 || (size_t)mesh >= mesh_shapes.size() || !read_face_track(ld, *sm, mesh_shapes[(size_t)mesh], &face)) continue;
                    an.duration = fmaxf(an.duration, face.times.back());
                    an.faces.push_back(std::move(face));
                    continue;
                }
                std::string interp = sm->str_at("interpolation", "LINEAR");
                out.interpolation = interp == "STEP" ? 1 : interp == "CUBICSPLINE" ? 2 : 0;
                size_t nkeys = 0;
                if (!ld.read_accessor_float(sm->int_at("input", -1), 1, out.times, &nkeys)) continue;
                int comps = out.path == 1 ? 4 : 3;
                if (!ld.read_accessor_float(sm->int_at("output", -1), comps, out.values, nullptr)) continue;
                if (!out.times.empty()) an.duration = fmaxf(an.duration, out.times.back());
                an.channels.push_back(std::move(out));
            }
            model->anims.push_back(std::move(an));
        }
    }
    float bmin[3] = { 1e30f, 1e30f, 1e30f }, bmax[3] = { -1e30f, -1e30f, -1e30f };

    const Value *nodes = ld.root->get("nodes");
    std::vector<char> visited(nodes ? nodes->size() : 0, 0);
    // coarser levels are drawn through the mesh they belong to
    for (size_t i = 0; i < visited.size(); ++i) visited[i] = lods.is_level_node(i);

    struct Walker {
        dai_renderer *r;
        Loader &ld; const Value *nodes; dai_model *model;
        std::vector<std::vector<Prim>> &mesh_prims;
        float *bmin, *bmax;
        std::vector<char> &visited;

        void add_reach(const Prim &p, int skin) {
            if (skin < 0 || (size_t)skin >= model->skins.size()) return;
            const Skin &worn = model->skins[(size_t)skin];
            const size_t joints = std::min(p.reach.size(), worn.joints.size());
            for (size_t j = 0; j < joints; ++j) model->reach[worn.offset + j].take_in(p.reach[j]);
        }

        // parent_draw: the piece a child should point at, -1 at the root.
        // parent_world: that piece's world matrix, needed to turn a flattened
        // world transform back into a local one.
        void walk(int index, const M4 &parent, int parent_draw, const M4 &parent_world) {
            const Value *n = nodes ? nodes->at((size_t)index) : nullptr;
            if (!n || visited[(size_t)index]) return;
            visited[(size_t)index] = 1;

            M4 local = m4_identity();
            if (const Value *m = n->get("matrix")) {
                for (int i = 0; i < 16; ++i) local.m[i] = (float)m->at((size_t)i)->num(0);
            } else {
                float t[3] = { 0,0,0 }, q[4] = { 0,0,0,1 }, s[3] = { 1,1,1 };
                if (const Value *v = n->get("translation")) for (int i = 0; i < 3; ++i) t[i] = (float)v->at((size_t)i)->num(0);
                if (const Value *v = n->get("rotation")) for (int i = 0; i < 4; ++i) q[i] = (float)v->at((size_t)i)->num(i == 3 ? 1 : 0);
                if (const Value *v = n->get("scale")) for (int i = 0; i < 3; ++i) s[i] = (float)v->at((size_t)i)->num(1);
                local = m4_trs(t, q, s);
            }
            M4 world = m4_mul(parent, local);

            int first_here = -1;
            int mesh = n->int_at("mesh", -1);
            if (mesh >= 0 && (size_t)mesh < mesh_prims.size()) {
                // Where this node sits relative to the nearest ancestor that
                // also draws something. A group node in between contributes its
                // transform but no piece, so the link skips it.
                M4 rel = parent_draw >= 0 ? m4_mul(m4_invert_affine(parent_world), world) : world;
                for (const Prim &p : mesh_prims[(size_t)mesh]) {
                    if (first_here < 0) first_here = (int)model->nodes.size();
                    dai_model_node mn{};
                    mn.mesh = p.mesh;
                    mn.material = p.material;
                    dai_render_material_shape(r, p.material, daigltf::uv_aspect(p.uv, world.m));
                    m4_decompose(world, &mn.position, &mn.rotation, &mn.scale);
                    // Several primitives on one node are siblings, not a chain:
                    // they all sit at the same place and share one parent.
                    mn.parent = parent_draw;
                    m4_decompose(rel, &mn.local_position, &mn.local_rotation, &mn.local_scale);
                    mn.bounds_min = { p.lo[0], p.lo[1], p.lo[2] };
                    mn.bounds_max = { p.hi[0], p.hi[1], p.hi[2] };
                    std::snprintf(mn.name, sizeof(mn.name), "%s", n->str_at("name", ""));
                    model->nodes.push_back(mn);
                    model->node_of_draw.push_back(index);
                    model->skin_of_draw.push_back(n->int_at("skin", -1));
                    model->surface_of_draw.push_back(p.surface);
                    add_reach(p, model->skin_of_draw.back());
                    // real bounds: transform the mesh AABB corners, not the pivot.
                    // A pivot based box says a 4 m limb is 1 m tall, and every
                    // camera that frames the model then sits inside it.
                    for (int cx = 0; cx < 8; ++cx) {
                        float local[3] = { (cx & 1) ? p.hi[0] : p.lo[0],
                                           (cx & 2) ? p.hi[1] : p.lo[1],
                                           (cx & 4) ? p.hi[2] : p.lo[2] };
                        float wp[3];
                        for (int i = 0; i < 3; ++i)
                            wp[i] = world.m[0*4+i]*local[0] + world.m[1*4+i]*local[1] + world.m[2*4+i]*local[2] + world.m[3*4+i];
                        for (int i = 0; i < 3; ++i) {
                            if (wp[i] < bmin[i]) bmin[i] = wp[i];
                            if (wp[i] > bmax[i]) bmax[i] = wp[i];
                        }
                    }
                }
            }
            // A node that drew something becomes the parent for everything
            // below it; one that did not passes its own parent through.
            int child_parent = first_here >= 0 ? first_here : parent_draw;
            const M4 &child_world = first_here >= 0 ? world : parent_world;
            if (const Value *ch = n->get("children"))
                for (size_t i = 0; i < ch->size(); ++i)
                    walk(ch->at(i)->integer(-1), world, child_parent, child_world);
        }
    } walker{ r, ld, nodes, model, mesh_prims, bmin, bmax, visited };

    M4 ident = m4_identity();
    bool walked_any = false;
    if (const Value *scenes = ld.root->get("scenes")) {
        int si = ld.root->int_at("scene", 0);
        const Value *sc = scenes->at((size_t)(si < 0 ? 0 : si));
        if (sc) {
            if (const Value *list = sc->get("nodes")) {
                for (size_t i = 0; i < list->size(); ++i) walker.walk(list->at(i)->integer(-1), ident, -1, ident);
                walked_any = true;
            }
        }
    }
    if (!walked_any && nodes)                       // no scene: take every root node
        for (size_t i = 0; i < nodes->size(); ++i) walker.walk((int)i, ident, -1, ident);

    model->shapes = std::move(shape_names);
    model->info.animations = (uint32_t)model->anims.size();
    model->info.skins = (uint32_t)model->skins.size();
    model->info.nodes = (uint32_t)model->nodes.size();
    model->info.meshes = 0;
    for (auto &v : mesh_prims) model->info.meshes += (uint32_t)v.size();
    model->info.materials = (uint32_t)materials.size();
    model->info.textures = (uint32_t)tex_cache.size();
    model->info.triangles = total_tris;
    model->info.vertices = total_verts;
    if (model->nodes.empty()) { bmin[0]=bmin[1]=bmin[2]=bmax[0]=bmax[1]=bmax[2]=0; }
    model->info.bounds_min = { bmin[0], bmin[1], bmin[2] };
    model->info.bounds_max = { bmax[0], bmax[1], bmax[2] };
    model->owned_meshes = std::move(owned_meshes);
    model->owned_textures = std::move(owned_textures);
    model->owned_materials = std::move(owned_materials);
    return model;
}

namespace {
// The path based entry point is the memory one with a sidecar that reads from
// the file's own directory. One code path for both, so a .gltf with external
// buffers behaves the same whether it came off disk or out of a pack.
struct DiskSidecar { std::string dir; std::vector<uint8_t> buf; };
int disk_sidecar(const char *uri, const void **out, size_t *out_size, void *user) {
    DiskSidecar *d = (DiskSidecar *)user;
    if (!read_file(d->dir + "/" + uri, d->buf)) return 0;
    *out = d->buf.data(); *out_size = d->buf.size();
    return 1;
}
} // namespace

dai_model *dai_gltf_load(dai_renderer *r, const char *path, char *err, size_t err_len) {
    if (!r || !path) {
        if (err && err_len) std::snprintf(err, err_len, "no renderer or path");
        return nullptr;
    }
    std::vector<uint8_t> file;
    if (!read_file(path, file)) {
        if (err && err_len) std::snprintf(err, err_len, "cannot read file");
        return nullptr;
    }
    DiskSidecar side;
    side.dir = dir_of(path);
    return dai_gltf_load_memory(r, file.data(), file.size(), disk_sidecar, &side, err, err_len);
}

void dai_model_free(dai_model *m) { delete m; }

void dai_model_release(dai_renderer *r, dai_model *m) {
    if (!m) return;
    if (r) {
        // Order matters: materials stop referencing textures first, then the
        // textures go. Freeing the other way round makes unbind_texture walk
        // materials that are already recycled.
        for (dai_material mat : m->owned_materials) dai_render_material_destroy(r, mat);
        for (dai_texture t : m->owned_textures) dai_render_texture_destroy(r, t);
        for (dai_mesh me : m->owned_meshes) dai_render_mesh_destroy(r, me);
    }
    delete m;
}

dai_model_info dai_model_get_info(const dai_model *m) { return m ? m->info : dai_model_info{}; }
uint32_t dai_model_node_count(const dai_model *m) { return m ? (uint32_t)m->nodes.size() : 0; }

const dai_model_node *dai_model_node_at(const dai_model *m, uint32_t i) {
    return (m && i < m->nodes.size()) ? &m->nodes[i] : nullptr;
}

const dai_model_node *dai_model_find(const dai_model *m, const char *name) {
    if (!m || !name) return nullptr;
    for (const dai_model_node &n : m->nodes) if (!std::strcmp(n.name, name)) return &n;
    for (size_t i = 0; i < m->nodes.size(); ++i) if (m->surface_of_draw[i] == name) return &m->nodes[i];
    return nullptr;
}

const char *dai_model_material_name(const dai_model *m, uint32_t index) {
    return m && index < m->surface_of_draw.size() ? m->surface_of_draw[index].c_str() : "";
}

uint32_t dai_model_wear_shared(dai_model *m, dai_model_material_fn find, void *user) {
    if (!m || !find) return 0;
    uint32_t found = 0;
    for (size_t i = 0; i < m->nodes.size(); ++i) {
        if (!dai_matfile_is_file(m->surface_of_draw[i].c_str())) continue;
        const dai_material shared = find(m->surface_of_draw[i].c_str(), user);
        if (!shared) continue;
        m->nodes[i].material = shared;
        ++found;
    }
    return found;
}

// ---------------------------------------------------------------- animation

uint32_t dai_model_animation_count(const dai_model *m) { return m ? (uint32_t)m->anims.size() : 0; }

int dai_model_animation_gait(const dai_model *m, uint32_t index, float speed[2], const uint8_t **contacts,
                             uint32_t *frames) {
    if (!m || index >= m->anims.size()) return 0;
    const auto &animation = m->anims[index];
    speed[0] = animation.speed[0];
    speed[1] = animation.speed[1];
    *contacts = animation.contacts.data();
    *frames = (uint32_t)animation.contacts.size();
    return 1;
}

dai_animation_info dai_model_animation_at(const dai_model *m, uint32_t index) {
    dai_animation_info info{};
    if (!m || index >= m->anims.size()) return info;
    const Animation &a = m->anims[index];
    std::snprintf(info.name, sizeof(info.name), "%s", a.name.c_str());
    info.duration = a.duration;
    info.channels = (uint32_t)a.channels.size();
    return info;
}

// ---- raw clip data, for dai_anim.h -------------------------------------
//
// Handed out as pointers into the model's own vectors. No copy, no ownership,
// and no dai_anim type in sight: the importer must keep linking into tools
// that have no animation system compiled in.

uint32_t dai_model_animation_channel_count(const dai_model *m, uint32_t animation) {
    if (!m || animation >= m->anims.size()) return 0;
    return (uint32_t)m->anims[animation].channels.size();
}

int dai_model_animation_channel_at(const dai_model *m, uint32_t animation,
                                   uint32_t channel, dai_animation_channel *out) {
    if (!m || !out || animation >= m->anims.size()) return 0;
    const Animation &a = m->anims[animation];
    if (channel >= a.channels.size()) return 0;
    const Channel &c = a.channels[channel];
    out->node          = c.node;
    out->path          = (uint32_t)c.path;
    out->interpolation = (uint32_t)c.interpolation;
    out->keys          = (uint32_t)c.times.size();
    out->times         = c.times.empty() ? nullptr : c.times.data();
    out->values        = c.values.empty() ? nullptr : c.values.data();
    return 1;
}

uint32_t dai_model_hierarchy_count(const dai_model *m) { return m ? (uint32_t)m->raw.size() : 0; }

int dai_model_hierarchy_node(const dai_model *m, uint32_t index, const char **name, int32_t *parent) {
    if (!m || index >= m->raw.size()) return 0;
    if (name) *name = m->raw[index].name.c_str();
    if (!parent) return 1;
    *parent = -1;
    for (size_t i = 0; i < m->raw.size(); ++i)
        for (int child : m->raw[i].children)
            if (child == (int)index) *parent = (int32_t)i;
    return 1;
}

uint32_t dai_model_rest_pose(const dai_model *m, float *trs, uint32_t max_nodes) {
    if (!m) return 0;
    const uint32_t n = (uint32_t)m->raw.size();
    if (!trs) return n;
    for (uint32_t i = 0; i < n && i < max_nodes; ++i) {
        const RawNode &rn = m->raw[i];
        float *o = trs + (size_t)i * 10;
        if (rn.has_matrix) {
            // A node written as a matrix still has to become TRS: that is the
            // only form a pose can be blended in.
            dai_vec3 t{}, s{}; dai_quat q{};
            m4_decompose(rn.matrix, &t, &q, &s);
            o[0] = t.x; o[1] = t.y; o[2] = t.z;
            o[3] = q.x; o[4] = q.y; o[5] = q.z; o[6] = q.w;
            o[7] = s.x; o[8] = s.y; o[9] = s.z;
        } else {
            o[0] = rn.t[0]; o[1] = rn.t[1]; o[2] = rn.t[2];
            o[3] = rn.r[0]; o[4] = rn.r[1]; o[5] = rn.r[2]; o[6] = rn.r[3];
            o[7] = rn.s[0]; o[8] = rn.s[1]; o[9] = rn.s[2];
        }
    }
    return n;
}

namespace {
uint32_t finish_pose_fwd(dai_model *m, std::vector<RawNode> &posed, float *joints, uint32_t max_joints);
}

uint32_t dai_model_pose_local(dai_model *m, const float *trs, uint32_t node_count,
                              float *joints, uint32_t max_joints) {
    if (!m || !trs) return 0;
    std::vector<RawNode> posed = m->raw;
    for (size_t i = 0; i < posed.size() && i < node_count; ++i) {
        const float *v = trs + i * 10;
        RawNode &n = posed[i];
        n.has_matrix = false;                 // the caller handed us TRS, so TRS it is
        n.t[0] = v[0]; n.t[1] = v[1]; n.t[2] = v[2];
        n.r[0] = v[3]; n.r[1] = v[4]; n.r[2] = v[5]; n.r[3] = v[6];
        n.s[0] = v[7]; n.s[1] = v[8]; n.s[2] = v[9];
    }
    return finish_pose_fwd(m, posed, joints, max_joints);
}

namespace {

// Sampling one channel. glTF guarantees the times are sorted, so a binary
// search is correct and O(log n) - which matters once a rig has a few hundred
// keys per bone and you are posing a crowd.
void sample_channel(const Channel &c, float t, float *out, int comps) {
    if (c.times.empty()) return;
    size_t n = c.times.size();
    if (t <= c.times.front()) {
        for (int i = 0; i < comps; ++i) out[i] = c.values[(c.interpolation == 2 ? comps : 0) + i];
        return;
    }
    if (t >= c.times.back()) {
        size_t last = n - 1;
        size_t base = c.interpolation == 2 ? (last * 3 + 1) * (size_t)comps : last * (size_t)comps;
        for (int i = 0; i < comps; ++i) out[i] = c.values[base + (size_t)i];
        return;
    }
    size_t lo = 0, hi = n - 1;
    while (hi - lo > 1) { size_t mid = (lo + hi) / 2; if (c.times[mid] <= t) lo = mid; else hi = mid; }
    float span = c.times[hi] - c.times[lo];
    float u = span > 1e-9f ? (t - c.times[lo]) / span : 0.0f;

    if (c.interpolation == 1) {                       // STEP
        for (int i = 0; i < comps; ++i) out[i] = c.values[lo * (size_t)comps + (size_t)i];
        return;
    }
    if (c.interpolation == 2) {                       // CUBICSPLINE: in-tangent, value, out-tangent
        const float *v0 = &c.values[(lo * 3 + 1) * (size_t)comps];
        const float *b0 = &c.values[(lo * 3 + 2) * (size_t)comps];
        const float *a1 = &c.values[(hi * 3 + 0) * (size_t)comps];
        const float *v1 = &c.values[(hi * 3 + 1) * (size_t)comps];
        float u2 = u * u, u3 = u2 * u;
        float h00 = 2*u3 - 3*u2 + 1, h10 = u3 - 2*u2 + u, h01 = -2*u3 + 3*u2, h11 = u3 - u2;
        for (int i = 0; i < comps; ++i)
            out[i] = h00 * v0[i] + h10 * span * b0[i] + h01 * v1[i] + h11 * span * a1[i];
        return;
    }

    const float *va = &c.values[lo * (size_t)comps];
    const float *vb = &c.values[hi * (size_t)comps];
    if (comps == 4) {                                  // rotations: shortest arc slerp
        float dot = va[0]*vb[0] + va[1]*vb[1] + va[2]*vb[2] + va[3]*vb[3];
        float sign = dot < 0.0f ? -1.0f : 1.0f;
        dot = fabsf(dot);
        float k0, k1;
        if (dot > 0.9995f) { k0 = 1.0f - u; k1 = u; }
        else {
            float theta = acosf(dot), st = sinf(theta);
            k0 = sinf((1.0f - u) * theta) / st;
            k1 = sinf(u * theta) / st;
        }
        float len = 0.0f;
        for (int i = 0; i < 4; ++i) { out[i] = k0 * va[i] + k1 * sign * vb[i]; len += out[i] * out[i]; }
        len = sqrtf(len);
        if (len > 1e-8f) for (int i = 0; i < 4; ++i) out[i] /= len;
    } else {
        for (int i = 0; i < comps; ++i) out[i] = va[i] + (vb[i] - va[i]) * u;
    }
}

} // namespace

namespace {

// Samples one clip into a copy of the rest hierarchy.
void apply_clip(dai_model *m, std::vector<RawNode> &posed, int animation, float time);

void blend_nodes(std::vector<RawNode> &dst, const std::vector<RawNode> &b, float w) {
    for (size_t i = 0; i < dst.size() && i < b.size(); ++i) {
        RawNode &a = dst[i];
        const RawNode &bb = b[i];
        for (int k = 0; k < 3; ++k) {
            a.t[k] += (bb.t[k] - a.t[k]) * w;
            a.s[k] += (bb.s[k] - a.s[k]) * w;
        }
        // rotations: shortest arc, normalised - a linear mix of quaternions
        // shortens the bone, which reads as a limb that shrinks mid stride
        float dot = a.r[0]*bb.r[0] + a.r[1]*bb.r[1] + a.r[2]*bb.r[2] + a.r[3]*bb.r[3];
        float sign = dot < 0.0f ? -1.0f : 1.0f;
        dot = fabsf(dot);
        float k0, k1;
        if (dot > 0.9995f) { k0 = 1.0f - w; k1 = w; }
        else {
            float theta = acosf(dot), st = sinf(theta);
            k0 = sinf((1.0f - w) * theta) / st;
            k1 = sinf(w * theta) / st;
        }
        float len = 0.0f;
        for (int k = 0; k < 4; ++k) { a.r[k] = k0 * a.r[k] + k1 * sign * bb.r[k]; len += a.r[k] * a.r[k]; }
        len = sqrtf(len);
        if (len > 1e-8f) for (int k = 0; k < 4; ++k) a.r[k] /= len;
    }
}

// Turns a posed hierarchy into joint matrices (and moves the rigid pieces).
uint32_t finish_pose(dai_model *m, std::vector<RawNode> &posed, float *joints, uint32_t max_joints);

} // namespace

uint32_t dai_model_pose_blend(dai_model *m, int anim_a, float time_a,
                              int anim_b, float time_b, float weight,
                              float *joints, uint32_t max_joints) {
    if (!m) return 0;
    std::vector<RawNode> a = m->raw;
    apply_clip(m, a, anim_a, time_a);
    if (weight > 0.0f && anim_b >= 0) {
        std::vector<RawNode> b = m->raw;
        apply_clip(m, b, anim_b, time_b);
        blend_nodes(a, b, weight > 1.0f ? 1.0f : weight);
    }
    return finish_pose(m, a, joints, max_joints);
}

uint32_t dai_model_sample(dai_model *m, int animation, float time, float *trs, uint32_t max_nodes) {
    if (!m || !trs) return 0;
    std::vector<RawNode> posed = m->raw;
    apply_clip(m, posed, animation, time);
    for (size_t i = 0; i < posed.size() && i < max_nodes; ++i) {
        const RawNode &n = posed[i];
        float *o = trs + i * 10;
        dai_vec3 t{ n.t[0], n.t[1], n.t[2] }, sc{ n.s[0], n.s[1], n.s[2] };
        dai_quat q{ n.r[0], n.r[1], n.r[2], n.r[3] };
        if (n.has_matrix) m4_decompose(n.matrix, &t, &q, &sc);
        o[0] = t.x; o[1] = t.y; o[2] = t.z;
        o[3] = q.x; o[4] = q.y; o[5] = q.z; o[6] = q.w;
        o[7] = sc.x; o[8] = sc.y; o[9] = sc.z;
    }
    return (uint32_t)posed.size();
}

uint32_t dai_model_pose(dai_model *m, int animation, float time, float *joints, uint32_t max_joints) {
    if (!m) return 0;

    std::vector<RawNode> posed = m->raw;
    if (animation >= 0 && (size_t)animation < m->anims.size()) {
        const Animation &a = m->anims[(size_t)animation];
        const float t = time_in_clip(a, time);
        for (const Channel &c : a.channels) {
            if (c.node < 0 || (size_t)c.node >= posed.size()) continue;
            RawNode &n = posed[(size_t)c.node];
            n.has_matrix = false;                       // an animated node is TRS by definition
            if (c.path == 0) sample_channel(c, t, n.t, 3);
            else if (c.path == 1) sample_channel(c, t, n.r, 4);
            else sample_channel(c, t, n.s, 3);
        }
    }

    return finish_pose(m, posed, joints, max_joints);
}

namespace {

void apply_clip(dai_model *m, std::vector<RawNode> &posed, int animation, float time) {
    if (animation < 0 || (size_t)animation >= m->anims.size()) return;
    const Animation &a = m->anims[(size_t)animation];
    const float t = time_in_clip(a, time);
    for (const Channel &c : a.channels) {
        if (c.node < 0 || (size_t)c.node >= posed.size()) continue;
        RawNode &n = posed[(size_t)c.node];
        n.has_matrix = false;
        if (c.path == 0) sample_channel(c, t, n.t, 3);
        else if (c.path == 1) sample_channel(c, t, n.r, 4);
        else sample_channel(c, t, n.s, 3);
    }
}

uint32_t finish_pose_fwd(dai_model *m, std::vector<RawNode> &posed, float *joints, uint32_t max_joints) {
    return finish_pose(m, posed, joints, max_joints);
}

uint32_t finish_pose(dai_model *m, std::vector<RawNode> &posed, float *joints, uint32_t max_joints) {
    // world transforms, parents before children
    m->world.assign(posed.size(), m4_identity());
    std::vector<char> done(posed.size(), 0);
    std::vector<int> parent(posed.size(), -1);
    for (size_t i = 0; i < posed.size(); ++i)
        for (int c : posed[i].children)
            if (c >= 0 && (size_t)c < parent.size()) parent[(size_t)c] = (int)i;

    struct Resolver {
        std::vector<RawNode> &posed;
        std::vector<M4> &world;
        std::vector<char> &done;
        std::vector<int> &parent;
        void resolve(int i) {
            if (i < 0 || done[(size_t)i]) return;
            done[(size_t)i] = 1;
            RawNode &n = posed[(size_t)i];
            M4 local = n.has_matrix ? n.matrix : m4_trs(n.t, n.r, n.s);
            int p = parent[(size_t)i];
            if (p >= 0) { resolve(p); world[(size_t)i] = m4_mul(world[(size_t)p], local); }
            else world[(size_t)i] = local;
        }
    } res{ posed, m->world, done, parent };
    for (size_t i = 0; i < posed.size(); ++i) res.resolve((int)i);

    // joint matrices: world * inverse bind, per skin, packed back to back
    uint32_t written = 0;
    for (const Skin &sk : m->skins) {
        for (size_t j = 0; j < sk.joints.size(); ++j) {
            uint32_t slot = sk.offset + (uint32_t)j;
            if (!joints || slot >= max_joints) continue;
            int node = sk.joints[j];
            M4 w = (node >= 0 && (size_t)node < m->world.size()) ? m->world[(size_t)node] : m4_identity();
            M4 jm = m4_mul(w, sk.inverse_bind[j]);
            std::memcpy(joints + (size_t)slot * 16, jm.m, 64);
            if (slot + 1 > written) written = slot + 1;
        }
    }

    // rigid pieces follow their node, so an animated prop moves too
    for (size_t i = 0; i < m->nodes.size(); ++i) {
        int node = i < m->node_of_draw.size() ? m->node_of_draw[i] : -1;
        if (node < 0 || (size_t)node >= m->world.size()) continue;
        if (i < m->skin_of_draw.size() && m->skin_of_draw[i] >= 0) continue;    // skinned: joints do it
        m4_decompose(m->world[(size_t)node], &m->nodes[i].position, &m->nodes[i].rotation, &m->nodes[i].scale);
    }
    return written;
}

} // namespace

int dai_model_node_position(dai_model *m, const char *name, int animation, float time, float position[3]) {
    if (!m || !name) return 0;
    for (size_t i = 0; i < m->raw.size(); ++i) {
        if (m->raw[i].name != name) continue;
        std::vector<RawNode> posed = m->raw;
        apply_clip(m, posed, animation, time);
        finish_pose(m, posed, nullptr, 0);
        for (int k = 0; k < 3; ++k) position[k] = m->world[i].m[12 + k];
        return 1;
    }
    return 0;
}

static std::vector<M4> joint_matrices(dai_model *m, int animation, float time) {
    std::vector<M4> joints(m->reach.size());
    if (!joints.empty()) dai_model_pose(m, animation, time, joints[0].m, (uint32_t)joints.size());
    return joints;
}

float dai_model_node_radius(const dai_model *m, uint32_t node) {
    for (size_t s = 0; m && s < m->skins.size(); ++s)
        for (size_t j = 0; j < m->skins[s].joints.size(); ++j) {
            const size_t at = m->skins[s].offset + j;
            if (m->skins[s].joints[j] != (int)node || at >= m->reach.size() || m->reach[at].empty()) continue;
            const daigltf::Reach &r = m->reach[at];
            const float size[3] = { r.hi[0] - r.lo[0], r.hi[1] - r.lo[1], r.hi[2] - r.lo[2] };
            // Half the mean of the two shorter sides: the longest runs along the bone.
            const float longest = std::max({ size[0], size[1], size[2] });
            return (size[0] + size[1] + size[2] - longest) / 4;
        }
    return 0;
}

int dai_model_pose_bounds(dai_model *m, int animation, float time, dai_vec3 *lo, dai_vec3 *hi) {
    if (!m) return 0;
    const std::vector<M4> joints = joint_matrices(m, animation, time);
    daigltf::Reach box;
    for (size_t j = 0; j < joints.size(); ++j) box.take_in(m->reach[j].moved(joints[j]));
    if (box.empty()) return 0;
    if (lo) *lo = { box.lo[0], box.lo[1], box.lo[2] };
    if (hi) *hi = { box.hi[0], box.hi[1], box.hi[2] };
    return 1;
}

uint32_t dai_model_pose_boxes(dai_model *m, int animation, float time, dai_vec3 offset, dai_quat rotation,
                              float scale, dai_model_box *out, uint32_t max) {
    if (!m || !out) return 0;
    const float at[3] = { offset.x, offset.y, offset.z }, turn[4] = { rotation.x, rotation.y, rotation.z, rotation.w };
    const float size[3] = { scale, scale, scale };
    const M4 placed = m4_trs(at, turn, size);
    const std::vector<M4> joints = joint_matrices(m, animation, time);
    uint32_t count = 0;
    for (size_t j = 0; j < joints.size() && count < max; ++j) {
        const daigltf::Reach &reach = m->reach[j];
        if (reach.empty()) continue;
        M4 middle = m4_identity();
        for (int k = 0; k < 3; ++k) middle.m[12 + k] = (reach.lo[k] + reach.hi[k]) * 0.5f;
        dai_vec3 grown{};
        dai_model_box &box = out[count++];
        m4_decompose(m4_mul(m4_mul(placed, joints[j]), middle), &box.centre, &box.rotation, &grown);
        box.half = { fabsf(grown.x) * (reach.hi[0] - reach.lo[0]) * 0.5f, fabsf(grown.y) * (reach.hi[1] - reach.lo[1]) * 0.5f,
                     fabsf(grown.z) * (reach.hi[2] - reach.lo[2]) * 0.5f };
    }
    return count;
}

uint32_t dai_model_shape_count(const dai_model *m) { return m ? (uint32_t)m->shapes.size() : 0; }

const char *dai_model_shape_name(const dai_model *m, uint32_t index) {
    return m && index < m->shapes.size() ? m->shapes[index].c_str() : "";
}

uint32_t dai_model_face(const dai_model *m, int animation, float time, float *weights, uint32_t max) {
    if (!m || !weights) return 0;
    const uint32_t count = std::min(max, (uint32_t)m->shapes.size());
    std::fill_n(weights, count, 0.0f);
    if (animation < 0 || (size_t)animation >= m->anims.size()) return count;
    const Animation &a = m->anims[(size_t)animation];
    const float t = time_in_clip(a, time);
    for (const FaceTrack &track : a.faces) sample_face(track, t, weights, count);
    return count;
}

uint32_t dai_model_instances(const dai_model *m, dai_render_instance *out, uint32_t max,
                             dai_vec3 offset, dai_quat rot, float scale) {
    if (!m || !out) return 0;
    if (scale == 0.0f) scale = 1.0f;
    auto rotate = [](dai_quat q, dai_vec3 v) {
        dai_vec3 u{ q.x, q.y, q.z };
        dai_vec3 uv{ u.y*v.z - u.z*v.y, u.z*v.x - u.x*v.z, u.x*v.y - u.y*v.x };
        dai_vec3 uu{ u.y*uv.z - u.z*uv.y, u.z*uv.x - u.x*uv.z, u.x*uv.y - u.y*uv.x };
        return dai_vec3{ v.x + 2.0f*(q.w*uv.x + uu.x), v.y + 2.0f*(q.w*uv.y + uu.y), v.z + 2.0f*(q.w*uv.z + uu.z) };
    };
    auto qmul = [](dai_quat a, dai_quat b) {
        return dai_quat{ a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
                         a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
                         a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
                         a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z };
    };
    uint32_t n = 0;
    for (size_t ni = 0; ni < m->nodes.size(); ++ni) {
        const dai_model_node &node = m->nodes[ni];
        if (n >= max) break;
        uint32_t idx = n;
        dai_render_instance &o = out[n++];
        o = dai_render_instance_default();
        dai_vec3 p = rotate(rot, dai_vec3{ node.position.x * scale, node.position.y * scale, node.position.z * scale });
        o.position = { p.x + offset.x, p.y + offset.y, p.z + offset.z };
        o.rotation = qmul(rot, node.rotation);
        o.scale = { node.scale.x * scale, node.scale.y * scale, node.scale.z * scale };
        o.mesh = node.mesh;
        o.material = node.material;
        o.color = { 1, 1, 1 };
        o.roughness = 1.0f;
        int skin = ni < m->skin_of_draw.size() ? m->skin_of_draw[ni] : -1;
        if (skin >= 0 && (size_t)skin < m->skins.size()) {
            o.joint_offset = m->skins[(size_t)skin].offset;
            o.joint_count = (uint32_t)m->skins[(size_t)skin].joints.size();
            // a skinned mesh is posed entirely by its joints: the node transform
            // is already baked into them, so the instance must stay neutral
            o.position = offset;
            o.rotation = rot;
            o.scale = { scale, scale, scale };
        }
        (void)idx;
    }
    return n;
}

} // extern "C"
