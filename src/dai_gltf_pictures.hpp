// The pictures of a glTF: which maps a material has and where their bytes are. The import and
// dai_gltf_announce (dai_gltf.cpp) both go through here, so they mean the same files and uses.
#ifndef DAI_GLTF_PICTURES_HPP
#define DAI_GLTF_PICTURES_HPP

#include "dai_gltf_common.hpp"

namespace {

struct MapSlot {
    const char *group;          // object of the material it sits in, null = the material itself
    const char *key;
    dai_texture_use use;
};

const MapSlot BASE_COLOR_MAP = { "pbrMetallicRoughness", "baseColorTexture", DAI_TEXTURE_COLOR_MAP };
const MapSlot ROUGHNESS_MAP = { "pbrMetallicRoughness", "metallicRoughnessTexture", DAI_TEXTURE_DATA_MAP };
const MapSlot NORMAL_MAP = { nullptr, "normalTexture", DAI_TEXTURE_NORMAL_MAP };
const MapSlot OCCLUSION_MAP = { nullptr, "occlusionTexture", DAI_TEXTURE_DATA_MAP };
const MapSlot EMISSIVE_MAP = { nullptr, "emissiveTexture", DAI_TEXTURE_COLOR_MAP };
const MapSlot ALL_MAPS[] = { BASE_COLOR_MAP, ROUGHNESS_MAP, NORMAL_MAP, OCCLUSION_MAP, EMISSIVE_MAP };

// Container, JSON and buffers into `ld`, whose sidecar is set. False with ld.err filled.
inline bool open_document(Loader &ld, const void *data, size_t size) {
    const uint8_t *const file = (const uint8_t *)data;
    const char *json_text = (const char *)file;
    size_t json_len = size;
    if (size > 12 && !std::memcmp(file, "glTF", 4)) {
        // GLB container: 12 byte header, then chunks (length, type, payload)
        json_text = nullptr;
        size_t pos = 12;
        while (pos + 8 <= size) {
            uint32_t clen, ctype;
            std::memcpy(&clen, file + pos, 4);
            std::memcpy(&ctype, file + pos + 4, 4);
            const uint8_t *payload = file + pos + 8;
            if (pos + 8 + clen > size) return ld.fail("truncated GLB chunk");
            if (ctype == 0x4E4F534A) { json_text = (const char *)payload; json_len = clen; }
            else if (ctype == 0x004E4942) { ld.glb_bin = payload; ld.glb_bin_size = clen; }
            pos += 8 + clen + ((4 - (clen & 3)) & 3);
        }
        if (!json_text) return ld.fail("GLB without a JSON chunk");
    }

    std::string jerr;
    if (!ld.doc.parse(json_text, json_len, &jerr)) return ld.fail("%s", jerr.c_str());
    ld.root = ld.doc.root();
    if (!ld.root || ld.root->type != Value::OBJECT) return ld.fail("glTF root is not an object");

    const Value *bufs = ld.root->get("buffers");
    for (size_t i = 0; bufs && i < bufs->size(); ++i) {
        std::vector<uint8_t> bytes;
        const char *uri = bufs->at(i)->str_at("uri", "");
        if (!uri[0]) {
            if (!ld.glb_bin) return ld.fail("buffer without uri and no GLB binary chunk");
            bytes.assign(ld.glb_bin, ld.glb_bin + ld.glb_bin_size);
        } else if (!std::strncmp(uri, "data:", 5)) {
            const char *comma = std::strchr(uri, ',');
            if (!comma) return ld.fail("malformed data uri");
            base64_decode(comma + 1, std::strlen(comma + 1), bytes);
        } else if (!ld.read_ref(uri_decode(uri), bytes)) {
            return ld.fail("cannot read external buffer");
        }
        ld.buffers.push_back(std::move(bytes));
    }
    return true;
}

// The image behind a map of a material, -1 if it has none there.
inline int image_of_map(const Loader &ld, const Value &material, const MapSlot &slot) {
    const Value *group = slot.group ? material.get(slot.group) : &material;
    const Value *map = group ? group->get(slot.key) : nullptr;
    const int index = map ? map->int_at("index", -1) : -1;
    const Value *textures = ld.root->get("textures");
    const Value *texture = index >= 0 && textures ? textures->at((size_t)index) : nullptr;
    return texture ? texture->int_at("source", -1) : -1;
}

// The bytes of an image, wherever the file keeps them.
inline bool picture_bytes(Loader &ld, int image, std::vector<uint8_t> *out) {
    const Value *images = ld.root->get("images");
    const Value *entry = image >= 0 && images ? images->at((size_t)image) : nullptr;
    if (!entry) return false;
    const char *uri = entry->str_at("uri", "");
    if (uri[0] && std::strncmp(uri, "data:", 5)) return ld.read_ref(uri_decode(uri), *out);
    if (uri[0]) {
        const char *comma = std::strchr(uri, ',');
        if (!comma) return false;
        base64_decode(comma + 1, std::strlen(comma + 1), *out);
        return true;
    }
    size_t size = 0;
    const uint8_t *bytes = ld.view_data(entry->int_at("bufferView", -1), &size, nullptr);
    if (bytes) out->assign(bytes, bytes + size);
    return bytes != nullptr;
}

// Hands `found` every picture of the file with what it is for, until it answers false. A broken
// file has none: the load says what is wrong with it.
template <class Found>
void each_picture(const void *data, size_t size, dai_gltf_read_fn sidecar, void *user, const Found &found) {
    Loader ld;
    ld.sidecar = sidecar; ld.sidecar_user = user;
    if (!data || !size || !open_document(ld, data, size)) return;
    const Value *materials = ld.root->get("materials");
    for (size_t i = 0; materials && i < materials->size(); ++i) {
        for (const MapSlot &slot : ALL_MAPS) {
            std::vector<uint8_t> bytes;
            if (picture_bytes(ld, image_of_map(ld, *materials->at(i), slot), &bytes) && !found(bytes, slot.use)) return;
        }
    }
}

}  // namespace

#endif
