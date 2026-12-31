#include "kept_pictures.hpp"

#include "../gputex/cache.hpp"

#include <string>

namespace daiparticles {
namespace {

std::string key_of(const char *name) { return std::string("particles-") + name + "-v" + std::to_string(PICTURES_VERSION); }

bool load(const char *name, Picture *out) {
    gputex::TextureData kept;
    if (!gputex::cache_load(key_of(name), &kept) || kept.format != gputex::Format::RGBA8) return false;
    out->width = kept.levels[0].w;
    out->height = kept.levels[0].h;
    out->rgba = std::move(kept.bytes);
    return true;
}

void store(const char *name, const Picture &picture) {
    gputex::TextureData kept;
    kept.add_level(picture.width, picture.height);
    kept.bytes = picture.rgba;
    gputex::cache_store(key_of(name), kept);
}

}  // namespace

PuffPictures kept_puff_pictures() {
    PuffPictures out;
    if (load("puffs-near", &out.near_sides) && load("puffs-far", &out.far_sides)) return out;
    out = puff_pictures();
    store("puffs-near", out.near_sides);
    store("puffs-far", out.far_sides);
    return out;
}

Picture kept_flame_pictures() {
    Picture out;
    if (load("flames", &out)) return out;
    out = flame_pictures();
    store("flames", out);
    return out;
}

}  // namespace daiparticles
