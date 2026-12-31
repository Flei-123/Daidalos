// The pictures of a .glb and what each is for, without a renderer: for whoever
// makes textures ready before the model is loaded (src/game/texture_ahead.cpp).
#ifndef DAI_GLTF_PICTURES_HPP
#define DAI_GLTF_PICTURES_HPP

#include "dai_json.hpp"
#include "dai_render.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace daigltf {

/* Where a material names a texture, and as what the importer loads it. */
struct TextureSlot {
    const char      *group;         // "" for the material itself
    const char      *name;
    dai_texture_use  use;

    const daijson::Value *in(const daijson::Value &material) const {
        const daijson::Value *owner = group[0] ? material.get(group) : &material;
        return owner ? owner->get(name) : nullptr;
    }
};

const TextureSlot BASE_COLOUR = { "pbrMetallicRoughness", "baseColorTexture", DAI_TEXTURE_COLOR_MAP };
const TextureSlot ROUGHNESS = { "pbrMetallicRoughness", "metallicRoughnessTexture", DAI_TEXTURE_DATA_MAP };
const TextureSlot NORMAL = { "", "normalTexture", DAI_TEXTURE_NORMAL_MAP };
const TextureSlot OCCLUSION = { "", "occlusionTexture", DAI_TEXTURE_DATA_MAP };
const TextureSlot EMISSIVE = { "", "emissiveTexture", DAI_TEXTURE_COLOR_MAP };

struct Picture {
    std::vector<uint8_t> file;
    dai_texture_use      use;
};

/* Each picture once per use. Empty for a file that is broken or keeps its
 * pictures beside it: the importer says so when it gets there. */
std::vector<Picture> pictures_of(const void *model, size_t size);

} // namespace daigltf

#endif
