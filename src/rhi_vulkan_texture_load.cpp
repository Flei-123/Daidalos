// Daidalos - Vulkan backend: from a picture to the bytes of a texture. Surface
// maps are block compressed when the GPU can read that, and kept on disk so it
// is done once (src/gputex/).
#include "dai_file.hpp"
#include "gputex/cache.hpp"
#include "gputex/compress.hpp"
#include "gputex/ktx2.hpp"
#include "gputex/mips.hpp"
#include "gputex/picture.hpp"
#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>

namespace {

using gputex::Content;
using gputex::Format;

struct UseInfo {
    const char *name;           // part of the cache key
    Content     content;
    bool        surface_map;
    Format      compressed;
};

const UseInfo &info_of(int use) {
    static const UseInfo uses[] = {
        { "values", Content::DATA, false, Format::RGBA8 },
        { "picture", Content::COLOUR, false, Format::RGBA8 },
        { "colour", Content::COLOUR, true, Format::BC7 },
        { "data", Content::DATA, true, Format::BC7 },
        { "normal", Content::NORMAL, true, Format::BC5 },
        { "foliage", Content::COVERED, true, Format::BC7 },
    };
    const int count = (int)(sizeof(uses) / sizeof(uses[0]));
    return uses[use >= 0 && use < count ? use : 0];
}

// Below this a picture costs next to nothing, and a ramp of a few pixels is
// worth more than its bytes.
const uint32_t SMALLEST_COMPRESSED = 64 * 64;

VkFormat vk_format(const gputex::TextureData &t) {
    switch (t.format) {
        case Format::BC5: return VK_FORMAT_BC5_UNORM_BLOCK;
        case Format::BC7: return t.srgb ? VK_FORMAT_BC7_SRGB_BLOCK : VK_FORMAT_BC7_UNORM_BLOCK;
        default: return t.srgb ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    }
}

float to_linear(uint8_t v, bool srgb) {
    const float x = v / 255.0f;
    return !srgb ? x : x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f);
}

// The smallest mip is the average of the picture already.
void remember_average(const gputex::TextureData &t, TextureEntry *entry) {
    gputex::TextureData last;
    const gputex::Level &l = t.levels.back();
    last.format = t.format;
    last.add_level(l.w, l.h);
    std::memcpy(last.level(0), t.level(t.levels.size() - 1), l.size);
    const std::vector<uint8_t> rgba = gputex::decompress(last);
    for (int c = 0; c < 4; ++c) {
        float sum = 0;
        for (size_t i = c; i < rgba.size(); i += 4) sum += to_linear(rgba[i], t.srgb && c < 3);
        entry->average[c] = sum * 4.0f / (float)rgba.size();
    }
}

dai_texture upload(dai_renderer *r, const gputex::TextureData &t) {
    const dai_texture made = vk_texture_upload(r, vk_format(t), t.bytes.data(), t.bytes.size(), t.levels);
    if (made < r->textures.size()) remember_average(t, &r->textures[made]);
    return made;
}

struct Pixels {
    const uint8_t *rgba = nullptr;
    uint32_t       w = 0, h = 0;
};

// `source` is what the picture is recognised by in the cache, `decode` is only
// asked for the pixels when they are needed.
dai_texture make_texture(dai_renderer *r, int use, const void *source, size_t size,
                         const std::function<bool(Pixels *)> &decode) {
    const UseInfo &info = info_of(use);
    const bool compress = info.surface_map && r->block_compression && r->compress_textures;
    const std::string key = compress ? gputex::cache_key((const uint8_t *)source, size, info.name) : "";
    gputex::TextureData texture;
    if (compress && gputex::cache_load(key, &texture)) return upload(r, texture);
    Pixels px;
    if (!decode(&px)) return 0;
    texture = gputex::build_mips(px.rgba, px.w, px.h, info.content);
    if (compress && px.w * px.h >= SMALLEST_COMPRESSED) {
        texture = gputex::compress(texture, info.compressed);
        gputex::cache_store(key, texture);
    }
    return upload(r, texture);
}

// A file already in blocks goes up as it is - if the GPU reads them, and if all
// its mips are there: a surface without them flickers in the distance.
bool ready_for_gpu(const dai_renderer *r, const gputex::TextureData &t) {
    const uint32_t edge = std::max(t.levels[0].w, t.levels[0].h);
    return t.format != Format::RGBA8 && r->block_compression && r->compress_textures && !(edge >> t.levels.size());
}

} // namespace

extern "C" {

dai_texture dai_render_texture_create(dai_renderer *r, const uint8_t *rgba, uint32_t w, uint32_t h, int use) {
    if (!r || !rgba || !w || !h) return 0;
    return make_texture(r, use, rgba, (size_t)w * h * 4, [&](Pixels *px) {
        *px = { rgba, w, h };
        return true;
    });
}

dai_texture dai_render_texture_load_memory(dai_renderer *r, const void *bytes, size_t len, int use) {
    if (!r || !bytes || !len) return 0;
    r->err[0] = 0;
    const uint8_t *const file = (const uint8_t *)bytes;
    gputex::TextureData blocks;
    if (gputex::is_ktx2(file, len) && gputex::read_ktx2(file, len, &blocks, nullptr) && ready_for_gpu(r, blocks)) {
        blocks.srgb = info_of(use).content == Content::COLOUR || info_of(use).content == Content::COVERED;      // the slot knows, not the file
        return upload(r, blocks);
    }
    gputex::Picture picture;
    return make_texture(r, use, bytes, len, [&](Pixels *px) {
        std::string why;
        const bool ok = gputex::read_picture(file, len, &picture, &why);
        // Also when it succeeds: a damaged file that still gave a picture says
        // what is wrong with it, and the editor shows that.
        std::snprintf(r->err, sizeof(r->err), "%s", why.c_str());
        *px = { picture.rgba.data(), picture.w, picture.h };
        return ok;
    });
}

dai_texture dai_render_texture_load(dai_renderer *r, const char *path, int use) {
    if (!r || !path) return 0;
    std::vector<uint8_t> bytes;
    if (!daifile::read(path, &bytes)) {
        std::snprintf(r->err, sizeof(r->err), "cannot open '%s'", path);
        return 0;
    }
    return dai_render_texture_load_memory(r, bytes.data(), bytes.size(), use);
}

int dai_render_texture_compression(dai_renderer *r, int on) {
    if (!r) return 0;
    r->compress_textures = on != 0;
    return r->compress_textures && r->block_compression;
}

} // extern "C"
