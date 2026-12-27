// The water surface: one quad, everything else happens per pixel in
// shaders/water.frag.

#include "rhi_vulkan_water.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "dai_terrain_lod.hpp"

namespace {

const uint32_t kRippleSize = 256;
const float CREST_LENGTH = 5.0f;      // of a wave's crest, over the way from one wave to the next

// Mirrors the Water block in shaders/include/water.glsl.
struct WaterUBO {
    float extent[4];      // min x, min z, max x, max z
    float surface[4];     // level, deep_at, shore_fade, ripple repeats per metre
    float motion[4];      // uv drift x, z, ripple strength, unused
    float shallow[4];     // rgb, w = 1 when a terrain is underneath
    float deep[4];        // rgb
    float ground[4];      // terrain origin x, z, metres per sample, samples
    float heights[4];     // lowest, span
    float layer[DAI_TERRAIN_LAYERS][4];
    Mat4  mirror;         // the rest is described in shaders/include/water.glsl
    float pane[4];
    float waves[4];
    float drift[4];
};

} // namespace

struct dai_water {
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set[FRAMES_IN_FLIGHT] = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    ScenePipeline *pipe = nullptr;
    VkSampler clamp = VK_NULL_HANDLE;    // the mirror must not wrap around
    GpuBuffer ubo[FRAMES_IN_FLIGHT];
    dai_texture ripples = 0;
};

namespace {

// Ripple normals derived from two octaves of the tileable noise.
dai_texture build_ripples(dai_renderer *r) {
    std::vector<uint8_t> noise = daiterrain::detail_noise(kRippleSize);
    std::vector<uint8_t> out((size_t)kRippleSize * kRippleSize * 4);
    auto h = [&](uint32_t x, uint32_t z) {
        const uint8_t *p = &noise[((size_t)(z % kRippleSize) * kRippleSize + x % kRippleSize) * 4];
        return (0.6f * p[1] + 0.4f * p[2]) / 255.0f;
    };
    for (uint32_t z = 0; z < kRippleSize; ++z)
        for (uint32_t x = 0; x < kRippleSize; ++x) {
            float n[3] = { (h(x + kRippleSize - 1, z) - h(x + 1, z)) * 6.0f,
                           (h(x, z + kRippleSize - 1) - h(x, z + 1)) * 6.0f, 1.0f };
            v_norm(n);
            uint8_t *p = &out[((size_t)z * kRippleSize + x) * 4];
            for (int c = 0; c < 3; ++c) p[c] = (uint8_t)std::lround((n[c] * 0.5f + 0.5f) * 255.0f);
            p[3] = 255;
        }
    return dai_render_texture_create(r, out.data(), kRippleSize, kRippleSize, 0);
}

bool build_descriptors(dai_renderer *r, dai_water *w) {
    VkSamplerCreateInfo si{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(r->dev, &si, nullptr, &w->clamp) != VK_SUCCESS) return false;
    VkDescriptorSetLayoutBinding b[6]{};
    for (uint32_t i = 0; i < 4; ++i)
        b[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    b[4] = { 4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
             VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    b[5] = { 5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = 6; dlc.pBindings = b;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &w->dsl) != VK_SUCCESS) return false;
    VkDescriptorPoolSize ps[2] = { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5 * FRAMES_IN_FLIGHT },
                                   { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES_IN_FLIGHT } };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = FRAMES_IN_FLIGHT; dpc.poolSizeCount = 2; dpc.pPoolSizes = ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &w->pool) != VK_SUCCESS) return false;
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    const std::vector<VkDescriptorSetLayout> layouts(FRAMES_IN_FLIGHT, w->dsl);
    dsa.descriptorPool = w->pool; dsa.descriptorSetCount = FRAMES_IN_FLIGHT; dsa.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &dsa, w->set) == VK_SUCCESS;
}

bool build_pipeline(dai_renderer *r, dai_water *w) {
    VkDescriptorSetLayout sets[2] = { r->dsl, w->dsl };
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    if (vkCreatePipelineLayout(r->dev, &plci, nullptr, &w->layout) != VK_SUCCESS) return false;
    PipelineSpec s;
    s.vert = "water.vert.spv"; s.frag = "water.frag.spv";
    s.layout = w->layout;
    s.blend = Blend::Premultiplied;   // the shore fades into what is underneath
    s.color = r->hdr_format;
    w->pipe = vk_create_scene_pipeline(r, s, SCENE_SPOT_SHADOWS | SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES | SCENE_HAZE |
                                             SCENE_AREA_LAMPS | SCENE_PAINTED_SKY | SCENE_AIR | SCENE_FINE_WATER |
                                             SCENE_SMOKE_SHADOW);
    return w->pipe != nullptr;
}

bool create_water(dai_renderer *r) {
    dai_water *w = new dai_water();
    r->water = w;
    bool ok = build_descriptors(r, w) && build_pipeline(r, w);
    for (GpuBuffer &ubo : w->ubo)
        ok = ok && vk_make_buffer(r, sizeof(WaterUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, HOST_MEMORY, &ubo, true);
    if (ok) w->ripples = build_ripples(r);
    if (ok && w->ripples) return true;
    vk_water_destroy(r);
    return false;
}

void mirror_values(const dai_renderer *r, const Reflection *mirror, WaterUBO *u) {
    const dai_water_desc &d = r->water_desc;
    const float speed = sqrtf(d.flow.x * d.flow.x + d.flow.y * d.flow.y);
    const float waves[4] = { speed > 0 ? d.flow.x / speed : 0.0f, speed > 0 ? d.flow.y / speed : 1.0f,
                             1.0f / CREST_LENGTH, d.gusts };
    const float drift[4] = { d.flow.x * d.time, d.flow.y * d.time, d.time, d.normal_map ? 1.0f : 0.0f };
    std::memcpy(u->waves, waves, sizeof(waves));
    std::memcpy(u->drift, drift, sizeof(drift));
    if (mirror) u->mirror = mirror->viewproj;
    vk_reflection_pane(r, u->pane);
}

WaterUBO water_values(const dai_water_desc &d, const TerrainFootprint *t) {
    WaterUBO u{};
    float size = d.ripple_size > 0.0f ? d.ripple_size : 9.0f;
    const float extent[4] = { d.min_x, d.min_z, d.max_x, d.max_z };
    const float surface[4] = { d.level, d.deep_at > 0 ? d.deep_at : 4.0f,
                               d.shore_fade > 0 ? d.shore_fade : 0.6f, 1.0f / size };
    // reduced to one repeat, so a long session keeps sub texel precision
    const float motion[4] = { fmodf(d.flow.x * d.time / size, 1.0f), fmodf(d.flow.y * d.time / size, 1.0f),
                              d.ripple_strength, 0 };
    const float shallow[4] = { d.shallow_color.x, d.shallow_color.y, d.shallow_color.z, t ? 1.0f : 0.0f };
    const float deep[4] = { d.deep_color.x, d.deep_color.y, d.deep_color.z, 0 };
    std::memcpy(u.extent, extent, sizeof(extent));
    std::memcpy(u.surface, surface, sizeof(surface));
    std::memcpy(u.motion, motion, sizeof(motion));
    std::memcpy(u.shallow, shallow, sizeof(shallow));
    std::memcpy(u.deep, deep, sizeof(deep));
    if (!t) return u;
    const float ground[4] = { t->origin_x, t->origin_z, t->spacing, (float)t->samples };
    std::memcpy(u.ground, ground, sizeof(ground));
    u.heights[0] = t->low; u.heights[1] = t->span;
    std::memcpy(u.layer, t->layer, sizeof(u.layer));
    return u;
}

// Rewritten every frame, each in its own slot: handles change with a new
// terrain, map or size.
void write_set(dai_renderer *r, dai_water *w, const TerrainFootprint *t) {
    const VkImageLayout READ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    auto texture = [&](dai_texture id, VkSampler sampler) {
        uint32_t i = id < r->textures.size() && r->textures[id].view ? id : 0;
        return VkDescriptorImageInfo{ sampler, r->textures[i].view, READ };
    };
    dai_texture map = r->water_desc.normal_map ? r->water_desc.normal_map : w->ripples;
    VkDescriptorImageInfo info[4] = { texture(map, r->tex_sampler), texture(0, w->clamp),
                                      texture(t ? t->height : 0, r->data_sampler),
                                      texture(t ? t->weights : 0, r->tex_sampler) };
    VkDescriptorImageInfo depth = texture(0, w->clamp);
    if (vk_reflection_view(r)) {
        info[1].imageView = vk_reflection_view(r);
        depth.imageView = vk_reflection_depth(r);
    }
    VkDescriptorBufferInfo bi{ w->ubo[r->slot].buf, 0, sizeof(WaterUBO) };
    VkWriteDescriptorSet wr[6]{};
    for (uint32_t i = 0; i < 6; ++i) {
        wr[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        wr[i].dstSet = w->set[r->slot]; wr[i].dstBinding = i; wr[i].descriptorCount = 1;
        wr[i].descriptorType = i == 4 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        if (i == 4) wr[i].pBufferInfo = &bi;
        else wr[i].pImageInfo = i < 4 ? &info[i] : &depth;
    }
    vkUpdateDescriptorSets(r->dev, 6, wr, 0, nullptr);
}

} // namespace

bool vk_water_prepare(dai_renderer *r, const Reflection *mirror) {
    if (!r->water_on) return true;
    if (!r->water && !create_water(r)) return false;
    TerrainFootprint foot{};
    const TerrainFootprint *t = vk_terrain_footprint(r, &foot) ? &foot : nullptr;
    WaterUBO u = water_values(r->water_desc, t);
    mirror_values(r, mirror, &u);
    std::memcpy(r->water->ubo[r->slot].mapped, &u, sizeof(u));
    write_set(r, r->water, t);
    return true;
}

void vk_water_draw(dai_renderer *r, uint32_t ubo_offset, bool fine) {
    dai_water *w = r->water;
    if (!r->water_on || !w) return;
    if (!vk_bind_scene_pipeline(r, w->pipe, fine ? SCENE_FINE_WATER : 0)) return;
    VkDescriptorSet sets[2] = { r->frame->dset, w->set[r->slot] };
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, w->layout, 0, 2, sets, 1, &ubo_offset);
    vkCmdDraw(r->cmd, 6, 1, 0, 0);
}

void vk_water_destroy(dai_renderer *r) {
    vk_reflection_destroy(r);
    dai_water *w = r->water;
    if (!w) return;
    vkDeviceWaitIdle(r->dev);
    dai_render_texture_destroy(r, w->ripples);
    for (GpuBuffer &ubo : w->ubo) vk_free_buffer(r, &ubo);
    vk_destroy_scene_pipeline(r, &w->pipe);
    if (w->layout) vkDestroyPipelineLayout(r->dev, w->layout, nullptr);
    if (w->pool) vkDestroyDescriptorPool(r->dev, w->pool, nullptr);
    if (w->dsl) vkDestroyDescriptorSetLayout(r->dev, w->dsl, nullptr);
    if (w->clamp) vkDestroySampler(r->dev, w->clamp, nullptr);
    delete w;
    r->water = nullptr;
}

extern "C" void dai_render_water(dai_renderer *r, const dai_water_desc *desc) {
    if (!r) return;
    r->water_on = desc != nullptr;
    if (desc) r->water_desc = *desc;
}
