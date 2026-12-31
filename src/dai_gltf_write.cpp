// Writing glTF: a JSON header describing accessors into one binary blob, both
// wrapped in chunks.

#ifdef _WIN32
#include <windows.h>
#endif
#include "dai_gltf_scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

const int kFloat = 5126, kUint = 5125, kUbyte = 5121;
const int kArrayBuffer = 34962, kElementBuffer = 34963;

void put_u32(std::vector<uint8_t> &b, uint32_t v) {
    b.insert(b.end(), (const uint8_t *)&v, (const uint8_t *)&v + 4);
}

void pad_to_4(std::vector<uint8_t> &b, uint8_t fill) {
    while (b.size() % 4) b.push_back(fill);
}

std::string fnum(float f) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%.9g", (double)f);
    return buf;
}

std::string quoted(const std::string &s) {
    std::string out = "\"";
    for (char c : s) out += (c == '"' || c == '\\' || (unsigned char)c < 0x20) ? '_' : c;
    return out + "\"";
}

void add_item(std::string &list, const std::string &item) {
    if (!list.empty()) list += ",";
    list += item;
}

std::string floats(const float *v, int n) {
    std::string out = "[";
    for (int i = 0; i < n; ++i) out += (i ? "," : "") + fnum(v[i]);
    return out + "]";
}

/* The binary chunk together with the views and accessors that describe it. */
struct Blob {
    std::vector<uint8_t> bin;
    std::string views, accessors;
    int view_count = 0, accessor_count = 0;

    int view(const void *data, size_t bytes, int target) {
        pad_to_4(bin, 0);
        std::string v = "{\"buffer\":0,\"byteOffset\":" + std::to_string(bin.size()) +
                        ",\"byteLength\":" + std::to_string(bytes);
        if (target) v += ",\"target\":" + std::to_string(target);
        add_item(views, v + "}");
        const uint8_t *p = static_cast<const uint8_t *>(data);
        bin.insert(bin.end(), p, p + bytes);
        return view_count++;
    }

    int accessor(int in_view, int component, size_t count, const char *type, const std::string &extra = "") {
        add_item(accessors, "{\"bufferView\":" + std::to_string(in_view) + ",\"componentType\":" +
                                std::to_string(component) + ",\"count\":" + std::to_string(count) +
                                ",\"type\":\"" + type + "\"" + extra + "}");
        return accessor_count++;
    }

    int float_accessor(const std::vector<float> &data, int width, const char *type, int target,
                       bool with_bounds = false) {
        std::string extra;
        if (with_bounds && !data.empty()) {
            std::vector<float> lo(data.begin(), data.begin() + width), hi = lo;
            for (size_t i = 0; i < data.size(); ++i) {
                const size_t c = i % width;
                if (data[i] < lo[c]) lo[c] = data[i];
                if (data[i] > hi[c]) hi[c] = data[i];
            }
            extra = ",\"min\":" + floats(lo.data(), width) + ",\"max\":" + floats(hi.data(), width);
        }
        return accessor(view(data.data(), data.size() * 4, target), kFloat, data.size() / width, type, extra);
    }
};

std::string skin_attributes(Blob &blob, const daigltf::Primitive &p) {
    std::vector<uint8_t> joints;
    std::vector<float> weights;
    for (uint32_t v = 0; v < p.vertex_count; ++v) {
        const dai_vertex &x = p.vertices[v];
        for (int k = 0; k < 4; ++k) {
            joints.push_back(x.weights[k] > 0 ? x.joints[k] : 0);
            weights.push_back(x.weights[k]);
        }
    }
    const int j = blob.accessor(blob.view(joints.data(), joints.size(), kArrayBuffer), kUbyte,
                                p.vertex_count, "VEC4");
    const int w = blob.float_accessor(weights, 4, "VEC4", kArrayBuffer);
    return ",\"JOINTS_0\":" + std::to_string(j) + ",\"WEIGHTS_0\":" + std::to_string(w);
}

/* All zero but for the vertices a shape moves. */
int sparse_accessor(Blob &blob, const std::vector<uint32_t> &at, const std::vector<float> &values, size_t count) {
    std::vector<float> lo(3, 0.0f), hi(3, 0.0f);
    for (size_t i = 0; i < values.size(); ++i) {
        lo[i % 3] = std::min(lo[i % 3], values[i]);
        hi[i % 3] = std::max(hi[i % 3], values[i]);
    }
    std::string sparse;
    if (!at.empty()) {
        const int indices = blob.view(at.data(), at.size() * 4, 0), moves = blob.view(values.data(), values.size() * 4, 0);
        sparse = ",\"sparse\":{\"count\":" + std::to_string(at.size()) + ",\"indices\":{\"bufferView\":" + std::to_string(indices) +
                 ",\"componentType\":" + std::to_string(kUint) + "},\"values\":{\"bufferView\":" + std::to_string(moves) + "}}";
    }
    add_item(blob.accessors, "{\"componentType\":" + std::to_string(kFloat) + ",\"count\":" + std::to_string(count) +
                                 ",\"type\":\"VEC3\",\"min\":" + floats(lo.data(), 3) + ",\"max\":" + floats(hi.data(), 3) + sparse + "}");
    return blob.accessor_count++;
}

std::string shape_list(Blob &blob, const daigltf::Primitive &p) {
    std::string out;
    int nothing = -1;       /* shared by the shapes that leave this primitive alone: each needs an attribute */
    for (const daigltf::Shape &s : p.shapes) {
        if (s.vertices.empty()) {
            if (nothing < 0) nothing = sparse_accessor(blob, {}, {}, p.vertex_count);
            add_item(out, "{\"POSITION\":" + std::to_string(nothing) + "}");
            continue;
        }
        const int move = sparse_accessor(blob, s.vertices, s.moves, p.vertex_count);
        const int turn = sparse_accessor(blob, s.vertices, s.turns, p.vertex_count);
        add_item(out, "{\"POSITION\":" + std::to_string(move) + ",\"NORMAL\":" + std::to_string(turn) + "}");
    }
    return out;
}

std::string primitive_json(Blob &blob, const daigltf::Primitive &p) {
    std::vector<float> pos, nrm, uv;
    for (uint32_t v = 0; v < p.vertex_count; ++v) {
        const dai_vertex &x = p.vertices[v];
        pos.insert(pos.end(), { x.position.x, x.position.y, x.position.z });
        nrm.insert(nrm.end(), { x.normal.x, x.normal.y, x.normal.z });
        if (p.uv) uv.insert(uv.end(), { x.u, x.v });
    }
    /* glTF requires min/max on POSITION: viewers frame the model with it */
    std::string attributes = "\"POSITION\":" + std::to_string(blob.float_accessor(pos, 3, "VEC3", kArrayBuffer, true));
    attributes += ",\"NORMAL\":" + std::to_string(blob.float_accessor(nrm, 3, "VEC3", kArrayBuffer));
    if (p.uv) attributes += ",\"TEXCOORD_0\":" + std::to_string(blob.float_accessor(uv, 2, "VEC2", kArrayBuffer));
    if (p.skinned) attributes += skin_attributes(blob, p);
    const int indices = blob.accessor(blob.view(p.indices, (size_t)p.index_count * 4, kElementBuffer), kUint,
                                      p.index_count, "SCALAR");
    std::string out = "{\"attributes\":{" + attributes + "},\"indices\":" + std::to_string(indices);
    if (p.material >= 0) out += ",\"material\":" + std::to_string(p.material);
    if (!p.shapes.empty()) out += ",\"targets\":[" + shape_list(blob, p) + "]";
    return out + "}";
}

std::string mesh_list(Blob &blob, const daigltf::Scene &s) {
    std::string out;
    for (const daigltf::Mesh &m : s.meshes) {
        std::string prims;
        for (const daigltf::Primitive &p : m.primitives) add_item(prims, primitive_json(blob, p));
        std::string names;
        for (const std::string &name : m.shape_names) add_item(names, quoted(name));
        if (!names.empty()) names = ",\"extras\":{\"targetNames\":[" + names + "]}";
        add_item(out, "{\"name\":" + quoted(m.name) + ",\"primitives\":[" + prims + "]" + names + "}");
    }
    return out;
}

std::string material_json(const daigltf::Material &m) {
    std::string pbr = "\"baseColorFactor\":[" + fnum(m.base_color[0]) + "," + fnum(m.base_color[1]) + "," +
                      fnum(m.base_color[2]) + ",1],\"metallicFactor\":" + fnum(m.metallic) +
                      ",\"roughnessFactor\":" + fnum(m.roughness);
    auto texture = [](int i) { return "{\"index\":" + std::to_string(i) + "}"; };
    if (m.base_image >= 0) pbr += ",\"baseColorTexture\":" + texture(m.base_image);
    if (m.orm_image >= 0) pbr += ",\"metallicRoughnessTexture\":" + texture(m.orm_image);
    std::string out = "{\"name\":" + quoted(m.name) + ",\"pbrMetallicRoughness\":{" + pbr + "}";
    if (m.orm_image >= 0 && m.orm_has_occlusion) out += ",\"occlusionTexture\":" + texture(m.orm_image);
    if (m.normal_image >= 0) out += ",\"normalTexture\":" + texture(m.normal_image);
    if (m.emissive_image >= 0) out += ",\"emissiveTexture\":" + texture(m.emissive_image);
    out += ",\"emissiveFactor\":" + floats(m.emissive, 3);
    if (m.alpha_cutoff > 0) out += ",\"alphaMode\":\"MASK\",\"alphaCutoff\":" + fnum(m.alpha_cutoff);
    if (m.double_sided) out += ",\"doubleSided\":true";
    std::string extensions;
    if (m.transparency > 0)
        add_item(extensions, "\"KHR_materials_transmission\":{\"transmissionFactor\":" + fnum(m.transparency) + "}");
    if (m.thickness > 0)
        add_item(extensions, "\"KHR_materials_volume\":{\"thicknessFactor\":" + fnum(m.thickness) +
                             "},\"KHR_materials_ior\":{\"ior\":" + fnum(m.refraction) + "}");
    if (m.translucency > 0)
        add_item(extensions, "\"KHR_materials_diffuse_transmission\":{\"diffuseTransmissionFactor\":" + fnum(m.translucency) + "}");
    if (!extensions.empty()) out += ",\"extensions\":{" + extensions + "}";
    std::string extras;
    if (m.charred > 0) extras = "\"charred\":" + fnum(m.charred) + ",\"embers\":" + fnum(m.embers);
    if (m.nature > 0) add_item(extras, "\"nature\":\"" + std::string(daigltf::NATURE_NAMES[m.nature]) + "\"");
    if (m.moisture > 0) add_item(extras, "\"moisture\":" + fnum(m.moisture));
    if (!extras.empty()) out += ",\"extras\":{" + extras + "}";
    return out + "}";
}

const char *mime_type(const std::vector<uint8_t> &picture) {
    return picture.size() > 1 && picture[0] == 0xFF && picture[1] == 0xD8 ? "image/jpeg" : "image/png";
}

/* MSFT_screencoverage has one entry per level including the node itself: the
 * size at which that level hands over. The last one is never left. */
std::string lod_json(const daigltf::Node &n) {
    if (n.lods.empty()) return "";
    std::string ids, coverage;
    for (size_t i = 0; i < n.lods.size(); ++i) {
        add_item(ids, std::to_string(n.lods[i]));
        add_item(coverage, fnum(n.lod_screen[i]));
    }
    add_item(coverage, "0");
    return ",\"extensions\":{\"MSFT_lod\":{\"ids\":[" + ids + "]}},\"extras\":{\"MSFT_screencoverage\":[" +
           coverage + "]}";
}

std::string node_list(const daigltf::Scene &s, std::string *roots, bool *has_lods) {
    std::string out;
    std::vector<char> is_level(s.nodes.size(), 0);
    for (const daigltf::Node &n : s.nodes)
        for (int level : n.lods) { is_level[(size_t)level] = 1; *has_lods = true; }
    for (size_t i = 0; i < s.nodes.size(); ++i) {
        const daigltf::Node &n = s.nodes[i];
        std::string node = "{\"name\":" + quoted(n.name);
        if (n.mesh >= 0) node += ",\"mesh\":" + std::to_string(n.mesh);
        if (n.skin >= 0) node += ",\"skin\":" + std::to_string(n.skin);
        if (n.translation[0] != 0 || n.translation[1] != 0 || n.translation[2] != 0)
            node += ",\"translation\":" + floats(n.translation, 3);
        if (n.rotation[0] != 0 || n.rotation[1] != 0 || n.rotation[2] != 0)
            node += ",\"rotation\":" + floats(n.rotation, 4);
        std::string children;
        for (size_t c = 0; c < s.nodes.size(); ++c)
            if (s.nodes[c].parent == (int)i) add_item(children, std::to_string(c));
        if (!children.empty()) node += ",\"children\":[" + children + "]";
        add_item(out, node + lod_json(n) + "}");
        if (n.parent < 0 && !is_level[i]) add_item(*roots, std::to_string(i));
    }
    return out;
}

std::string skin_list(Blob &blob, const daigltf::Scene &s) {
    std::string out;
    for (const daigltf::Skin &skin : s.skins) {
        std::string joints;
        for (int j : skin.joints) add_item(joints, std::to_string(j));
        const int ibm = blob.float_accessor(skin.inverse_bind, 16, "MAT4", 0);
        add_item(out, "{\"inverseBindMatrices\":" + std::to_string(ibm) + ",\"joints\":[" + joints + "]}");
    }
    return out;
}

std::string animation_list(Blob &blob, const daigltf::Scene &s) {
    std::string out;
    for (const daigltf::Animation &a : s.animations) {
        std::string samplers, channels;
        for (size_t i = 0; i < a.channels.size(); ++i) {
            const daigltf::Channel &c = a.channels[i];
            const int in = blob.float_accessor(c.times, 1, "SCALAR", 0, true);
            static const struct { int width; const char *type, *name; } PATHS[] = {
                { 3, "VEC3", "translation" }, { 4, "VEC4", "rotation" }, { 1, "SCALAR", "weights" } };
            const auto &path = PATHS[c.path];
            const int value = blob.float_accessor(c.values, path.width, path.type, 0);
            add_item(samplers, "{\"input\":" + std::to_string(in) + ",\"output\":" + std::to_string(value) + "}");
            add_item(channels, "{\"sampler\":" + std::to_string(i) + ",\"target\":{\"node\":" +
                                   std::to_string(c.node) + ",\"path\":\"" +
                                   path.name + "\"}}");
        }
        const std::string extras = a.extras.empty() ? std::string() : ",\"extras\":" + a.extras;
        add_item(out, "{\"name\":" + quoted(a.name) + ",\"samplers\":[" + samplers + "],\"channels\":[" +
                          channels + "]" + extras + "}");
    }
    return out;
}

std::string section(const char *name, const std::string &items) {
    return items.empty() ? std::string() : std::string(",\"") + name + "\":[" + items + "]";
}

std::string scene_json(Blob &blob, const daigltf::Scene &s) {
    std::string roots, materials, textures, images;
    const std::string meshes = mesh_list(blob, s);
    bool has_lods = false;
    const std::string nodes = node_list(s, &roots, &has_lods);
    const std::string skins = skin_list(blob, s);
    const std::string animations = animation_list(blob, s);
    std::string extensions;
    if (has_lods) add_item(extensions, "\"MSFT_lod\"");
    bool has_glass = false, has_thick_glass = false, has_leaves = false;
    for (const daigltf::Material &m : s.materials) {
        add_item(materials, material_json(m));
        has_glass = has_glass || m.transparency > 0;
        has_thick_glass = has_thick_glass || m.thickness > 0;
        has_leaves = has_leaves || m.translucency > 0;
    }
    if (has_glass) add_item(extensions, "\"KHR_materials_transmission\"");
    if (has_thick_glass) add_item(extensions, "\"KHR_materials_volume\",\"KHR_materials_ior\"");
    if (has_leaves) add_item(extensions, "\"KHR_materials_diffuse_transmission\"");
    for (size_t i = 0; i < s.images.size(); ++i) {
        const int v = blob.view(s.images[i].data(), s.images[i].size(), 0);
        add_item(images, "{\"bufferView\":" + std::to_string(v) + ",\"mimeType\":\"" + mime_type(s.images[i]) + "\"}");
        add_item(textures, "{\"source\":" + std::to_string(i) + "}");
    }
    pad_to_4(blob.bin, 0);
    return "{\"asset\":{\"version\":\"2.0\",\"generator\":\"daidalos\"}," +
           (extensions.empty() ? std::string() : "\"extensionsUsed\":[" + extensions + "],") + "\"scene\":0,"
           "\"scenes\":[{\"nodes\":[" + roots + "]}]" +
           section("nodes", nodes) + section("meshes", meshes) + section("materials", materials) +
           section("textures", textures) + section("images", images) + section("skins", skins) +
           section("animations", animations) + section("accessors", blob.accessors) +
           section("bufferViews", blob.views) +
           ",\"buffers\":[{\"byteLength\":" + std::to_string(blob.bin.size()) + "}]}";
}

std::vector<uint8_t> container(const std::string &json, const std::vector<uint8_t> &bin) {
    std::vector<uint8_t> jchunk(json.begin(), json.end());
    pad_to_4(jchunk, ' ');          // JSON pads with spaces, BIN with zeroes
    std::vector<uint8_t> out = { 'g', 'l', 'T', 'F' };
    out.reserve(28 + jchunk.size() + bin.size());
    put_u32(out, 2);
    put_u32(out, (uint32_t)(12 + 8 + jchunk.size() + 8 + bin.size()));
    put_u32(out, (uint32_t)jchunk.size());
    put_u32(out, 0x4E4F534A);       // JSON
    out.insert(out.end(), jchunk.begin(), jchunk.end());
    put_u32(out, (uint32_t)bin.size());
    put_u32(out, 0x004E4942);       // BIN
    out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

/* Temp file and rename, so a failed write never leaves half a .glb where the
 * good one used to be. */
bool replace_file(const char *path, const std::vector<uint8_t> &data, std::string *err) {
    auto fail = [&](const char *m) {
        if (err) *err = m;
        return false;
    };
    std::string tmp = std::string(path) + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return fail("cannot create the output file");
    bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (std::fflush(f) == 0) && ok;
    std::fclose(f);
    if (!ok) { std::remove(tmp.c_str()); return fail("write failed"); }
#ifdef _WIN32
    if (!MoveFileExA(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING)) { std::remove(tmp.c_str()); return fail("rename failed"); }
#else
    if (std::rename(tmp.c_str(), path) != 0) { std::remove(tmp.c_str()); return fail("rename failed"); }
#endif
    return true;
}

} // namespace

namespace daigltf {

std::vector<uint8_t> glb_bytes(const Scene &scene) {
    Blob blob;
    const std::string json = scene_json(blob, scene);
    return container(json, blob.bin);
}

bool write_glb(const char *path, const Scene &scene, std::string *err) {
    return replace_file(path, glb_bytes(scene), err);
}

} // namespace daigltf

extern "C" dai_result dai_gltf_write(const char *path, const dai_mesh_write *meshes, uint32_t count,
                                     char *err, size_t err_len) {
    auto fail = [&](const char *m) {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return DAI_ERR_INVALID_ARG;
    };
    if (!path || !meshes || !count) return fail("nothing to write");
    daigltf::Scene scene;
    for (uint32_t i = 0; i < count; ++i) {
        const dai_mesh_write &m = meshes[i];
        if (!m.vertices || !m.vertex_count || !m.indices || !m.index_count) continue;
        daigltf::Primitive p;
        p.vertices = m.vertices;
        p.vertex_count = m.vertex_count;
        p.indices = m.indices;
        p.index_count = m.index_count;
        daigltf::Mesh mesh;
        mesh.name = m.name && m.name[0] ? m.name : "piece";
        mesh.primitives.push_back(p);
        daigltf::Node node;
        node.name = mesh.name;
        node.mesh = (int)scene.meshes.size();
        scene.meshes.push_back(mesh);
        scene.nodes.push_back(node);
    }
    if (scene.meshes.empty()) return fail("every mesh was empty");
    std::string error;
    if (!daigltf::write_glb(path, scene, &error)) return fail(error.c_str());
    return DAI_OK;
}
