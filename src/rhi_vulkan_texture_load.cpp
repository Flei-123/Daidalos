// Daidalos - Vulkan backend: from a picture to the bytes of a texture. Surface
// maps are block compressed when the GPU can read that, and kept on disk so it
// is done once (src/gputex/).
#include "dai_file.hpp"
#include "gputex/cache.hpp"
#include "gputex/compress.hpp"
#include "gputex/reference.hpp"
#include "gputex/prepare.hpp"
#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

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

gputex::Purpose purpose_of(const dai_renderer *r, int use) {
    const UseInfo &info = info_of(use);
    const bool compress = info.surface_map && r->block_compression && r->compress_textures;
    return { info.name, info.content, info.compressed, compress };
}

// What an announced picture is found again by: the same file for the same use.
std::string announced_key(const uint8_t *file, size_t size, const gputex::Purpose &purpose) {
    return gputex::cache_key(file, size, purpose.name) + (purpose.compress ? "" : "-raw");
}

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

void loading_step(dai_renderer *r) {
    if (r->loading_step) r->loading_step(r->loading_user);
}

// Uploaded on this thread, which is the only one that touches the GPU.
dai_texture finished(dai_renderer *r, const gputex::TextureData &t) {
    const dai_texture made = upload(r, t);
    loading_step(r);
    return made;
}

dai_texture make_texture(dai_renderer *r, int use, const void *source, size_t size, const gputex::Decode &decode) {
    gputex::TextureData texture;
    if (!gputex::prepare((const uint8_t *)source, size, purpose_of(r, use), decode, &texture)) return 0;
    return finished(r, texture);
}

// A file already in blocks goes up as it is - if the GPU reads them, and if all
// its mips are there: a surface without them flickers in the distance.
bool ready_for_gpu(const dai_renderer *r, const gputex::TextureData &t) {
    const uint32_t edge = std::max(t.levels[0].w, t.levels[0].h);
    return t.format != Format::RGBA8 && r->block_compression && r->compress_textures && !(edge >> t.levels.size());
}

bool goes_up_as_it_is(const dai_renderer *r, const uint8_t *file, size_t len, int use, gputex::TextureData *out) {
    if (!gputex::is_prepared(file, len) || !gputex::read_prepared(file, len, out, nullptr) || !ready_for_gpu(r, *out))
        return false;
    const Content content = info_of(use).content;          // the slot knows, not the file
    out->srgb = content == Content::COLOUR || content == Content::COVERED;
    return true;
}

} // namespace

extern "C" {

dai_texture dai_render_texture_create(dai_renderer *r, const uint8_t *rgba, uint32_t w, uint32_t h, int use) {
    if (!r || !rgba || !w || !h) return 0;
    return make_texture(r, use, rgba, (size_t)w * h * 4, [&](const uint8_t **pixels, uint32_t *width, uint32_t *height) {
        *pixels = rgba;
        *width = w;
        *height = h;
        return true;
    });
}

dai_texture dai_render_texture_load_memory(dai_renderer *r, const void *bytes, size_t len, int use) {
    if (!r || !bytes || !len) return 0;
    r->err[0] = 0;
    const uint8_t *const file = (const uint8_t *)bytes;
    gputex::TextureData blocks;
    if (goes_up_as_it_is(r, file, len, use, &blocks)) return finished(r, blocks);
    const gputex::Purpose purpose = purpose_of(r, use);
    gputex::Prepared made;
    if (!r->ahead || !r->ahead->take(announced_key(file, len, purpose), &made, [r] { loading_step(r); }))
        made = gputex::prepare_file(file, len, purpose);
    // Also when it succeeds: a damaged file that still gave a picture says
    // what is wrong with it, and the editor shows that.
    std::snprintf(r->err, sizeof(r->err), "%s", made.why.c_str());
    return made.ok ? finished(r, made.texture) : 0;
}

void dai_render_texture_announce(dai_renderer *r, const void *bytes, size_t len, int use) {
    if (!r || !bytes || !len) return;
    const uint8_t *const file = (const uint8_t *)bytes;
    gputex::TextureData blocks;
    if (goes_up_as_it_is(r, file, len, use, &blocks)) return;
    const gputex::Purpose purpose = purpose_of(r, use);
    const auto copy = std::make_shared<std::vector<uint8_t>>(file, file + len);
    if (!r->ahead) r->ahead = std::make_unique<gputex::Ahead>();
    r->ahead->announce(announced_key(file, len, purpose),
                       [copy, purpose] { return gputex::prepare_file(copy->data(), copy->size(), purpose); });
    loading_step(r);        // reading and hashing a scene's pictures takes a while by itself
}

void dai_render_texture_keep(const dai_renderer *r, const void *bytes, size_t len, int use) {
    if (!r || !bytes || !len) return;
    const gputex::Purpose purpose = purpose_of(r, use);
    if (purpose.compress && !gputex::is_prepared((const uint8_t *)bytes, len)) gputex::keep_file((const uint8_t *)bytes, len, purpose);
}

void dai_render_texture_announce_file(dai_renderer *r, const char *path, int use) {
    std::vector<uint8_t> bytes;
    if (r && path && daifile::read(path, &bytes)) dai_render_texture_announce(r, bytes.data(), bytes.size(), use);
}

void dai_render_texture_announced(dai_renderer *r, uint32_t *taken, uint32_t *announced) {
    *taken = *announced = 0;
    if (r && r->ahead) r->ahead->progress(taken, announced);
}

void dai_render_texture_announce_end(dai_renderer *r) {
    if (r && r->ahead) r->ahead->clear();
}

void dai_render_loading_step(dai_renderer *r) {
    if (r) loading_step(r);
}

void dai_render_loading_hook(dai_renderer *r, void (*step)(void *user), void *user) {
    if (!r) return;
    r->loading_step = step;
    r->loading_user = user;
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
