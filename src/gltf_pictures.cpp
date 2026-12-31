#include "gltf_pictures.hpp"

#include "dai_gltf_common.hpp"

#include <set>
#include <utility>

namespace daigltf {

std::vector<Picture> pictures_of(const void *model, size_t size) {
    std::vector<Picture> out;
    Loader file;
    file.sidecar = [](const char *, const void **, size_t *, void *) { return 0; };
    if (!model || !size || !file.open((const uint8_t *)model, size)) return out;
    const Value *materials = file.root->get("materials");
    std::set<std::pair<int, int>> seen;
    for (size_t i = 0; materials && i < materials->size(); ++i) {
        for (const TextureSlot *slot : { &BASE_COLOUR, &ROUGHNESS, &NORMAL, &OCCLUSION, &EMISSIVE }) {
            const Value *texture = slot->in(*materials->at(i));
            const int image = texture ? file.image_of(*texture) : -1;
            if (image < 0 || !seen.insert({ image, slot->use }).second) continue;
            Picture picture{ {}, slot->use };
            if (file.image_bytes(image, picture.file)) out.push_back(std::move(picture));
        }
    }
    return out;
}

} // namespace daigltf
