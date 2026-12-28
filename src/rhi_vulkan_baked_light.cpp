// Daidalos - Vulkan backend: light computed beforehand (include/dai_baked_light.h).
// Two array textures and a table for the light map, three volumes for the
// probes. shaders/include/baked_light.glsl reads them.

#include "dai_baked_light.h"
#include "half_float.hpp"
#include "rhi_vulkan_light_groups.hpp"
#include "rhi_vulkan_bounce.hpp"
#include "rhi_vulkan_image.hpp"

#include <algorithm>
#include <cstdio>

namespace {

// binding numbers of set 0, see baked_light.glsl and mesh.vert
enum { BIND_LIGHT_MAP = 5, BIND_LIGHT_DIRECTION = 6, BIND_PROBES = 7, BIND_LIGHT_RECTS = 8 };

} // namespace

struct dai_baked_images {
    Image irradiance, direction, probes[3];
    GpuBuffer table;            // the groups' factors, then the rectangles (light_rects.glsl)
    uint32_t groups = 0;
    VkSampler sampler = VK_NULL_HANDLE;
    float probe_origin[4] = {}, probe_scale[4] = {};
    bool active = false;
};

namespace {

bool filled(dai_renderer *r, const ImageSpec &spec, const void *bytes, size_t size, Image *out) {
    return vk_image_create(r, spec, out) && vk_image_fill(r, spec, *out, bytes, size);
}

// The pages of the groups follow the plain ones, one array for all.
bool make_light_map(dai_renderer *r, const dai_baked_light &l, dai_baked_images *b) {
    ImageSpec s;
    s.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    s.width = s.height = l.page_size;
    const size_t page = (size_t)l.page_size * l.page_size;
    const std::vector<uint32_t> all = vk_group_pages(l);
    s.layers = (uint32_t)(all.size() / page);
    s.format = VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
    if (!filled(r, s, all.data(), all.size() * 4, &b->irradiance)) return false;
    s.layers = l.pages;
    s.format = VK_FORMAT_R8G8B8A8_UNORM;
    return filled(r, s, l.direction, page * l.pages * 4, &b->direction);
}

// One grid per group behind the plain one, along z.
bool make_probes(dai_renderer *r, const dai_baked_light &l, dai_baked_images *b) {
    ImageSpec s;
    s.type = VK_IMAGE_VIEW_TYPE_3D;
    s.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    s.width = l.probe_count[0]; s.height = l.probe_count[1];
    s.depth = l.probe_count[2] * (1 + l.group_count);
    const size_t grid = (size_t)l.probe_count[0] * l.probe_count[1] * l.probe_count[2];
    std::vector<uint16_t> texels(grid * (1 + l.group_count) * 4);
    for (int colour = 0; colour < 3; ++colour) {
        for (size_t i = 0; i < grid * (1 + l.group_count); ++i) {
            const float *from = i < grid ? l.probes + i * 12 : l.group_probes + (i - grid) * 12;
            for (int k = 0; k < 4; ++k) texels[i * 4 + k] = half_float(from[colour * 4 + k]);
        }
        if (!filled(r, s, texels.data(), texels.size() * sizeof(uint16_t), &b->probes[colour])) return false;
    }
    return true;
}

bool make_table(dai_renderer *r, const dai_baked_light &l, dai_baked_images *b) {
    const std::vector<uint8_t> table = vk_light_table(l);
    b->groups = l.group_count;
    return vk_make_filled_buffer(r, table.data(), table.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &b->table);
}

// What stands in for the half that is missing, so every descriptor is valid.
struct StandIn {
    uint32_t black[1] = { 0 };
    uint8_t  even[4] = { 128, 128, 128, 128 };
    dai_light_rect rect{};
    float    dark[12] = {};
};

dai_baked_light completed(const dai_baked_light *light, const StandIn &empty) {
    dai_baked_light l = light ? *light : dai_baked_light{};
    if (!l.pages || !l.rect_count) {
        l.page_size = l.pages = l.rect_count = 1;
        l.irradiance = empty.black;
        l.direction = empty.even;
        l.rects = &empty.rect;
        l.group_count = 0;
    }
    if (!l.probe_count[0] || !l.probe_count[1] || !l.probe_count[2]) {
        for (uint32_t &n : l.probe_count) n = 1;
        l.probes = empty.dark;
        l.group_probes = nullptr;
    }
    // a map without probes has none for its groups either
    if (!l.group_probes) l.group_probes = empty.dark;
    return l;
}

void write_descriptors(dai_renderer *r, const dai_baked_images &b) {
    const VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    const VkDescriptorImageInfo images[6] = {
        { b.sampler, b.irradiance.view, layout }, { b.sampler, b.direction.view, layout },
        { b.sampler, b.probes[0].view, layout }, { b.sampler, b.probes[1].view, layout },
        { b.sampler, b.probes[2].view, layout },
        // the walls of the live grid; baked probes are never asked for theirs
        { b.sampler, b.probes[2].view, layout },
    };
    const VkDescriptorBufferInfo rects{ b.table.buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w[4]{};
    for (VkWriteDescriptorSet &one : w) {
        one = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        one.descriptorCount = 1;
        one.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    }
    w[0].dstBinding = BIND_LIGHT_MAP; w[0].pImageInfo = &images[0];
    w[1].dstBinding = BIND_LIGHT_DIRECTION; w[1].pImageInfo = &images[1];
    w[2].dstBinding = BIND_PROBES; w[2].pImageInfo = &images[2]; w[2].descriptorCount = 4;
    w[3].dstBinding = BIND_LIGHT_RECTS; w[3].pBufferInfo = &rects;
    w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    vk_frame_sets_write(r, w, 4);
}

void release(dai_renderer *r, dai_baked_images *b) {
    if (!b) return;
    for (Image *i : { &b->irradiance, &b->direction, &b->probes[0], &b->probes[1], &b->probes[2] }) vk_image_destroy(r, i);
    vk_free_buffer(r, &b->table);
    if (b->sampler) vkDestroySampler(r->dev, b->sampler, nullptr);
    delete b;
}

void place_probes(const dai_baked_light &l, bool present, dai_baked_images *b) {
    const float origin[3] = { l.probe_origin.x, l.probe_origin.y, l.probe_origin.z };
    const float spacing = l.probe_spacing > 0 ? l.probe_spacing : 1.0f;
    for (int a = 0; a < 3; ++a) {
        b->probe_origin[a] = origin[a] - spacing * 0.5f;    // a probe sits in the middle of its texel
        b->probe_scale[a] = 1.0f / (spacing * l.probe_count[a]);
    }
    b->probe_origin[3] = present ? 1.0f : 0.0f;
    b->probe_scale[3] = spacing;
}

bool replace(dai_renderer *r, const dai_baked_light *light) {
    const StandIn empty;
    const dai_baked_light l = completed(light, empty);
    dai_baked_images *b = new dai_baked_images();
    b->sampler = vk_smooth_sampler(r);
    if (!b->sampler || !make_light_map(r, l, b) || !make_probes(r, l, b) || !make_table(r, l, b)) {
        release(r, b);
        std::snprintf(r->err, sizeof(r->err), "no memory for the baked light");
        return false;
    }
    b->active = light != nullptr;
    place_probes(l, light && light->probes, b);
    write_descriptors(r, *b);
    vk_bounce_unbound(r);      // the live probes have to be put back
    release(r, r->baked_light);
    r->baked_light = b;
    return true;
}

} // namespace

bool vk_baked_light_init(dai_renderer *r) { return replace(r, nullptr); }

void vk_baked_light_destroy(dai_renderer *r) {
    release(r, r->baked_light);
    r->baked_light = nullptr;
}

void vk_baked_light_bind(dai_renderer *r) { write_descriptors(r, *r->baked_light); }

bool vk_baked_light_active(const dai_renderer *r) { return r->baked_light && r->baked_light->active; }

void vk_baked_light_group_factors(dai_renderer *r, const float *factors, uint32_t count) {
    const dai_baked_images &b = *r->baked_light;
    if (!b.groups) return;
    const VkLightGroupHeader header = vk_light_group_header(factors, std::min(count, b.groups), b.groups);
    vk_upload(r, b.table, 0, header.factors, sizeof(header.factors));
}

void vk_baked_light_uniforms(const dai_renderer *r, FrameUBO *u) {
    std::memcpy(u->probe_origin, r->baked_light->probe_origin, sizeof(u->probe_origin));
    std::memcpy(u->probe_scale, r->baked_light->probe_scale, sizeof(u->probe_scale));
}

extern "C" void dai_render_light_groups(dai_renderer *r, const float *factors, uint32_t count) {
    if (r && factors) vk_baked_light_group_factors(r, factors, count);
}

extern "C" dai_result dai_render_baked_light(dai_renderer *r, const dai_baked_light *light) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (light && light->pages && (!light->irradiance || !light->direction || !light->rects)) return DAI_ERR_INVALID_ARG;
    if (light && (light->group_count > DAI_LIGHT_GROUPS || (light->group_count && !light->group_irradiance)))
        return DAI_ERR_INVALID_ARG;
    if (!light && !vk_baked_light_active(r)) return DAI_OK;
    return replace(r, light) ? DAI_OK : DAI_ERR_OUT_OF_MEMORY;
}
