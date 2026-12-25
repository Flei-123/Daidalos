// Daidalos - Vulkan backend: displays, textures that get a new picture while
// they are shown, and the materials that glow with them.
//
// A picture is stored as the scene light that tonemap.frag turns back into
// exactly its colours, so a screen looks like its recording at any exposure.
// It is copied and mip mapped inside the next frame's command buffer: the
// barrier at the start of a frame keeps the frame before out of the way, and
// every frame slot has a staging buffer of its own, so nothing waits.

#include "rhi_vulkan.hpp"

#include <algorithm>
#include <string>

namespace {

const VkFormat FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;   // white is brighter than 1 in scene light
const uint16_t HALF_ONE = 0x3C00;

struct Display {
    dai_texture tex = 0;
    uint32_t width = 0, height = 0;
    uint16_t light[256] = {};               // sRGB code -> half float scene light at exposure 1
    std::vector<uint8_t> pending;           // RGB, empty = nothing new
    GpuBuffer staging[FRAMES_IN_FLIGHT];
    bool sampled = false;                   // has been filled once
};

struct Binding {
    std::string material;
    dai_texture tex = 0;
};

// A material that shows a display, and what it looked like before.
struct Shown {
    dai_material material = 0;
    MaterialEntry own;
};

// Positive values only, which is all a picture holds.
uint16_t to_half(float v) {
    if (v < 6.103515625e-05f) return (uint16_t)lroundf(v * 16777216.0f);    // subnormal: steps of 2^-24
    int exponent = 0;
    const float mantissa = frexpf(v, &exponent);                            // [0.5, 1)
    uint32_t bits = (uint32_t)lroundf((mantissa * 2.0f - 1.0f) * 1024.0f);
    --exponent;
    if (bits == 1024) { bits = 0; ++exponent; }
    return (uint16_t)(((uint32_t)(exponent + 15) << 10) | bits);
}

bool named(const MaterialEntry &m, const std::string &name) {
    // stored names are cut off at their field's size
    return m.set != VK_NULL_HANDLE && std::strncmp(m.name, name.c_str(), sizeof(m.name) - 1) == 0;
}

} // namespace

struct DisplayState {
    std::vector<Display> displays;
    std::vector<Binding> bindings;
    std::vector<Shown> shown;
};

namespace {

Display *find_display(dai_renderer *r, dai_texture tex) {
    if (!r->displays) return nullptr;
    for (Display &d : r->displays->displays)
        if (d.tex == tex) return &d;
    return nullptr;
}

Shown *find_shown(DisplayState &state, dai_material mat) {
    for (Shown &s : state.shown)
        if (s.material == mat) return &s;
    return nullptr;
}

const Binding *binding_of(const DisplayState &state, const MaterialEntry &m) {
    for (const Binding &b : state.bindings)
        if (named(m, b.material)) return &b;
    return nullptr;
}

// The material's own surface stays (roughness, transparency of nothing), its
// colour goes black and the picture is its only light.
void put_on(dai_renderer *r, MaterialEntry &m, dai_texture tex) {
    std::fill_n(m.p.base_color, 4, 0.0f);
    m.p.scalars[0] = 0.0f;      // metallic
    m.p.scalars[3] = 0.0f;      // transparency
    m.p.detail[1] = 0.0f;
    std::fill_n(m.tex, MATERIAL_MAPS, (dai_texture)0);
    m.tex[MAP_EMISSIVE] = tex;
    vk_material_rebind(r, m);
}

void take_off(dai_renderer *r, const Shown &s) {
    MaterialEntry &m = r->materials[s.material];
    const VkDescriptorSet set = m.set;
    m = s.own;
    m.set = set;
    vk_material_rebind(r, m);
}

void upload(dai_renderer *r, Display &d) {
    const size_t pixels = (size_t)d.width * d.height;
    GpuBuffer &staging = d.staging[r->slot];
    if (!vk_frame_reserve(r, &staging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, pixels * 4 * sizeof(uint16_t))) return;
    uint16_t *out = static_cast<uint16_t *>(staging.mapped);
    for (size_t i = 0; i < pixels; ++i) {
        for (int c = 0; c < 3; ++c) *out++ = d.light[d.pending[i * 3 + c]];
        *out++ = HALF_ONE;
    }
    d.pending.clear();
}

// Level 0 from the staging buffer, every further level half of the one before.
void record_copy(dai_renderer *r, Display &d) {
    const TextureEntry &t = r->textures[d.tex];
    const VkPipelineStageFlags2 shaders = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    vk_mip_barrier(r->cmd, t.image, 0, t.mips,
                   d.sampled ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, shaders, 0,
                   VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkBufferImageCopy copy{};
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageExtent = { d.width, d.height, 1 };
    vkCmdCopyBufferToImage(r->cmd, d.staging[r->slot].buf, t.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    int32_t w = (int32_t)d.width, h = (int32_t)d.height;
    for (uint32_t level = 0; level < t.mips; ++level) {
        vk_mip_barrier(r->cmd, t.image, level, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                       VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        if (level + 1 == t.mips) break;
        VkImageBlit blit{};
        blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
        blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level + 1, 0, 1 };
        blit.srcOffsets[1] = { w, h, 1 };
        w = std::max(1, w / 2);
        h = std::max(1, h / 2);
        blit.dstOffsets[1] = { w, h, 1 };
        vkCmdBlitImage(r->cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, t.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    }
    vk_mip_barrier(r->cmd, t.image, 0, t.mips, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_TRANSFER_BIT,
                   VK_ACCESS_2_TRANSFER_WRITE_BIT, shaders, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    d.sampled = true;
}

void free_staging(dai_renderer *r, Display &d) {
    for (GpuBuffer &b : d.staging) vk_free_buffer(r, &b);
}

} // namespace

void vk_display_prepare(dai_renderer *r) {
    DisplayState *state = r->displays;
    if (!state || state->bindings.empty()) return;
    // a probe is taken once and kept: dark, or it would mirror whichever
    // picture played then, and a jump would no longer match playing
    const float glow = vk_reflection_probes_capturing(r) ? 0.0f : 1.0f / r->exposure;
    for (size_t i = 1; i < r->materials.size(); ++i) {    // 0 is the default
        MaterialEntry &m = r->materials[i];
        const Binding *b = binding_of(*state, m);
        if (!b) continue;
        Shown *s = find_shown(*state, (dai_material)i);
        if (m.tex[MAP_EMISSIVE] != b->tex) {
            if (!s) {
                state->shown.push_back({ (dai_material)i, m });
            } else if (!find_display(r, m.tex[MAP_EMISSIVE])) {
                s->own = m;     // the host rewrote the material in the meantime
            }
            put_on(r, m, b->tex);
        }
        std::fill_n(m.p.emissive, 3, glow);
    }
}

void vk_display_record(dai_renderer *r) {
    if (!r->displays) return;
    for (Display &d : r->displays->displays) {
        if (d.pending.empty()) continue;
        upload(r, d);
        if (d.pending.empty()) record_copy(r, d);
    }
}

void vk_display_forget_texture(dai_renderer *r, dai_texture tex) {
    Display *d = find_display(r, tex);
    if (!d) return;
    DisplayState &state = *r->displays;
    std::vector<std::string> names;
    for (const Binding &b : state.bindings)
        if (b.tex == tex) names.push_back(b.material);
    for (const std::string &name : names) dai_render_material_show(r, name.c_str(), 0);
    free_staging(r, *d);
    state.displays.erase(state.displays.begin() + (d - state.displays.data()));
}

void vk_display_forget_material(dai_renderer *r, dai_material mat) {
    if (!r->displays) return;
    Shown *s = find_shown(*r->displays, mat);
    if (s) r->displays->shown.erase(r->displays->shown.begin() + (s - r->displays->shown.data()));
}

void vk_display_destroy(dai_renderer *r) {
    if (!r->displays) return;
    for (Display &d : r->displays->displays) free_staging(r, d);   // the images go with the textures
    delete r->displays;
    r->displays = nullptr;
}

extern "C" {

dai_texture dai_render_display_create(dai_renderer *r, uint32_t width, uint32_t height, float white) {
    if (!r || !width || !height) return 0;
    uint32_t mips = 1;
    while ((std::max(width, height) >> mips) > 0) ++mips;
    Display d;
    d.width = width;
    d.height = height;
    d.tex = vk_texture_create_empty(r, FORMAT, width, height, mips);
    if (!d.tex) return 0;
    for (int code = 0; code < 256; ++code) {
        const float shown = code / 255.0f * std::min(std::max(white, 0.0f), 0.98f);
        const float display[3] = { shown, shown, shown };
        float scene[3];
        vk_display_to_scene(display, 1.0f, scene);
        d.light[code] = to_half(scene[0]);
    }
    d.pending.assign((size_t)width * height * 3, 0);     // never shown unfilled
    if (!r->displays) r->displays = new DisplayState();
    r->displays->displays.push_back(std::move(d));
    return r->displays->displays.back().tex;
}

dai_result dai_render_display_write(dai_renderer *r, dai_texture display, const uint8_t *rgb) {
    if (!r || !rgb) return DAI_ERR_INVALID_ARG;
    Display *d = find_display(r, display);
    if (!d) return DAI_ERR_NOT_FOUND;
    d->pending.assign(rgb, rgb + (size_t)d->width * d->height * 3);
    return DAI_OK;
}

void dai_render_material_show(dai_renderer *r, const char *material, dai_texture display) {
    if (!r || !material || !r->displays) return;
    DisplayState &state = *r->displays;
    const auto same = [&](const Binding &b) { return b.material == material; };
    const auto found = std::find_if(state.bindings.begin(), state.bindings.end(), same);
    if (display && find_display(r, display)) {
        if (found != state.bindings.end()) found->tex = display;
        else state.bindings.push_back({ material, display });
        return;
    }
    if (found == state.bindings.end()) return;
    state.bindings.erase(found);
    for (size_t i = state.shown.size(); i-- > 0;) {
        if (!named(state.shown[i].own, material)) continue;
        take_off(r, state.shown[i]);
        state.shown.erase(state.shown.begin() + i);
    }
}

float dai_render_material_aspect(dai_renderer *r, const char *material) {
    if (!r || !material) return -1;
    float aspect = -1;
    for (size_t i = 1; i < r->materials.size() && aspect <= 0; ++i)
        if (named(r->materials[i], material)) aspect = r->materials[i].shape;
    return aspect;
}

} // extern "C"
