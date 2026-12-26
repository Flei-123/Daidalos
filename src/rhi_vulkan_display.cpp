// Daidalos - Vulkan backend: displays, textures that get a new picture while
// they are shown, and the materials that glow with them.
//
// A picture is stored as the scene light that tonemap.frag turns back into
// exactly its colours, so a screen looks like its recording at any exposure:
// as a share of its white, whose light is in the material. Reflections keep
// their copy in 8 bits, where nothing is brighter than 1.
// It is copied and mip mapped inside the next frame's command buffer: the
// barrier at the start of a frame keeps the frame before out of the way, and
// every frame slot has a staging buffer of its own, so nothing waits.

#include "half_float.hpp"
#include "rhi_vulkan.hpp"
#include "tone_curve.hpp"

#include <algorithm>
#include <string>

namespace {

const VkFormat FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;   // 8 bits would step in the dark
const uint16_t HALF_ONE = 0x3C00;

struct Display {
    dai_texture tex = 0;
    uint32_t width = 0, height = 0;
    float white = 0;                        // how bright the host wants its white
    int curve = DAI_TONE_AUTO;              // the picture on the GPU is made for
    float white_light = 0;                  // scene light of the white at exposure 1
    std::vector<uint8_t> picture;           // RGB, kept: another curve needs it again
    bool pending = true;                    // the GPU does not have it yet
    GpuBuffer staging[FRAMES_IN_FLIGHT];
    bool sampled = false;                   // has been filled once
    VkImageView level = VK_NULL_HANDLE;     // its largest level, to draw into; made for the first live picture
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

// Scene light of an sRGB pixel at exposure 1.
void light_of(const Display &d, const uint8_t rgb[3], float light[3]) {
    float shown[3];
    for (int c = 0; c < 3; ++c) shown[c] = rgb[c] / 255.0f * d.white;
    daitone::light_of_display(d.curve, shown, light);
}

void match_curve(const dai_renderer *r, Display &d) {
    if (d.curve == r->active.tone_curve) return;
    d.curve = r->active.tone_curve;
    const uint8_t white[3] = { 255, 255, 255 };
    float light[3];
    light_of(d, white, light);
    d.white_light = std::max(light[0], 1e-6f);
    d.pending = true;
}

// ACES bends every channel alone, so 256 values are all there are.
void write_by_table(const Display &d, uint16_t *out) {
    uint16_t table[256];
    for (int code = 0; code < 256; ++code) {
        const uint8_t grey[3] = { (uint8_t)code, (uint8_t)code, (uint8_t)code };
        float light[3];
        light_of(d, grey, light);
        table[code] = half_float(light[0] / d.white_light);
    }
    for (size_t i = 0; i < d.picture.size(); i += 3) {
        for (int c = 0; c < 3; ++c) *out++ = table[d.picture[i + c]];
        *out++ = HALF_ONE;
    }
}

void write_by_pixel(const Display &d, uint16_t *out) {
    for (size_t i = 0; i < d.picture.size(); i += 3) {
        float light[3];
        light_of(d, &d.picture[i], light);
        for (float value : light) *out++ = half_float(value / d.white_light);
        *out++ = HALF_ONE;
    }
}

bool upload(dai_renderer *r, Display &d) {
    const size_t pixels = (size_t)d.width * d.height;
    GpuBuffer &staging = d.staging[r->slot];
    if (!vk_frame_reserve(r, &staging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, pixels * 4 * sizeof(uint16_t))) return false;
    uint16_t *out = static_cast<uint16_t *>(staging.mapped);
    if (d.curve == DAI_TONE_NEUTRAL) write_by_pixel(d, out);
    else                             write_by_table(d, out);
    d.pending = false;
    return true;
}

// Every level half of the one before; the largest is there and waits to be copied from
// or into. Afterwards all of them are ready to be seen.
void fill_levels(dai_renderer *r, Display &d) {
    const TextureEntry &t = r->textures[d.tex];
    const VkPipelineStageFlags2 shaders = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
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
    r->textures[d.tex].version = ++r->content_version;
}

// Level 0 from the staging buffer.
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
    fill_levels(r, d);
}

void free_own(dai_renderer *r, Display &d) {
    for (GpuBuffer &b : d.staging) vk_free_buffer(r, &b);
    if (d.level) vkDestroyImageView(r->dev, d.level, nullptr);
    d.level = VK_NULL_HANDLE;
}

} // namespace

void vk_display_prepare(dai_renderer *r) {
    DisplayState *state = r->displays;
    if (!state) return;
    for (Display &d : state->displays) match_curve(r, d);
    if (state->bindings.empty()) return;
    // a probe is taken once and kept: dark, or it would mirror whichever
    // picture played then, and a jump would no longer match playing
    const float glow = vk_reflection_probes_capturing(r) ? 0.0f : 1.0f / r->exposure;       // of a white of 1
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
        std::fill_n(m.p.emissive, 3, glow * find_display(r, b->tex)->white_light);
    }
}

bool vk_is_display(dai_renderer *r, dai_texture tex) { return tex && find_display(r, tex); }

void vk_display_record(dai_renderer *r) {
    if (!r->displays) return;
    for (Display &d : r->displays->displays) {
        if (d.pending && upload(r, d)) record_copy(r, d);
    }
}

bool vk_display_draw_begin(dai_renderer *r, dai_texture tex, DisplayTarget *out) {
    Display *d = find_display(r, tex);
    if (!d) return false;
    const TextureEntry &t = r->textures[tex];
    if (!d->level) {
        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = t.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = t.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        if (vkCreateImageView(r->dev, &vi, nullptr, &d->level) != VK_SUCCESS) return false;
    }
    match_curve(r, *d);
    d->pending = false;
    vk_mip_barrier(r->cmd, t.image, 0, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    *out = { d->level, d->width, d->height, d->white, d->white_light };
    return true;
}

void vk_display_draw_end(dai_renderer *r, dai_texture tex) {
    Display &d = *find_display(r, tex);
    const TextureEntry &t = r->textures[tex];
    vk_mip_barrier(r->cmd, t.image, 0, 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    if (t.mips > 1)
        vk_mip_barrier(r->cmd, t.image, 1, t.mips - 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                       VK_PIPELINE_STAGE_2_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    fill_levels(r, d);
}

void vk_display_forget_texture(dai_renderer *r, dai_texture tex) {
    Display *d = find_display(r, tex);
    if (!d) return;
    r->hidden_displays.erase(tex);      // its number goes to the next texture
    DisplayState &state = *r->displays;
    std::vector<std::string> names;
    for (const Binding &b : state.bindings)
        if (b.tex == tex) names.push_back(b.material);
    for (const std::string &name : names) dai_render_material_show(r, name.c_str(), 0);
    free_own(r, *d);
    state.displays.erase(state.displays.begin() + (d - state.displays.data()));
}

void vk_display_forget_material(dai_renderer *r, dai_material mat) {
    if (!r->displays) return;
    Shown *s = find_shown(*r->displays, mat);
    if (s) r->displays->shown.erase(r->displays->shown.begin() + (s - r->displays->shown.data()));
}

void vk_display_destroy(dai_renderer *r) {
    if (!r->displays) return;
    for (Display &d : r->displays->displays) free_own(r, d);   // the images go with the textures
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
    d.white = std::min(std::max(white, 0.0f), 0.98f);
    d.picture.assign((size_t)width * height * 3, 0);     // never shown unfilled
    if (!r->displays) r->displays = new DisplayState();
    r->displays->displays.push_back(std::move(d));
    return r->displays->displays.back().tex;
}

dai_result dai_render_display_write(dai_renderer *r, dai_texture display, const uint8_t *rgb) {
    if (!r || !rgb) return DAI_ERR_INVALID_ARG;
    Display *d = find_display(r, display);
    if (!d) return DAI_ERR_NOT_FOUND;
    d->picture.assign(rgb, rgb + (size_t)d->width * d->height * 3);
    d->pending = true;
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

const char *dai_render_material_name(dai_renderer *r, dai_material mat) {
    return r && mat < r->materials.size() && r->materials[mat].set != VK_NULL_HANDLE ? r->materials[mat].name : "";
}

} // extern "C"
