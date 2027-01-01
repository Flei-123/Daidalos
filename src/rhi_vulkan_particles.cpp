// Particles: billboards of one kind each (shaders/particle.vert), drawn over the lit
// scene. They are drawn once per pixel, not per sample, and read the depth of the
// scene instead of being tested against it, so smoke has no edge where it meets a wall.

#include "rhi_vulkan_particles.hpp"

#include "dai_particles.h"
#include "particles/kept_pictures.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <chrono>
#include <algorithm>
#include <cstddef>
#include <future>
#include <memory>

namespace {

// Mirrors Push in shaders/include/particle.glsl.
struct ParticlePush {
    float atlas[4];
    float view[4];
};

// Set 1 of the particle shaders has the layout of a material.
enum ParticleMap { MAP_ATLAS, MAP_NEAR_SIDES, MAP_OTHER_SIDES, MAP_FLAMES, MAP_SCENE_DEPTH, PARTICLE_MAPS };
static_assert((int)PARTICLE_MAPS == (int)MATERIAL_MAPS, "both use mat_dsl");

enum { INTO_PASS, OVER_PICTURE, WAYS };

struct GameEffect {
    std::string key;                        // its code in dai_renderer::game_shaders
    ScenePipeline *pipes[WAYS] = {};
};

} // namespace

struct dai_particle_pass {
    ScenePipeline *pipes[WAYS] = {};
    std::vector<std::unique_ptr<GameEffect>> effects;     // stable: pipelines point into their keys
    VkDescriptorSet sets[FRAMES_IN_FLIGHT][WAYS] = {};
    VkSampler sampler = VK_NULL_HANDLE;
    dai_texture near_sides = 0, other_sides = 0, flames = 0;    // 0 = not made yet
    std::future<daiparticles::PuffPictures> coming_puffs;       // valid while they are computed
    std::future<daiparticles::Picture> coming_flames;
};

namespace {

bool build_pipelines(dai_renderer *r, const char *frag, ScenePipeline *(&pipes)[WAYS]) {
    PipelineSpec s;
    s.vert = "particle.vert.spv"; s.frag = frag;
    s.layout = r->layout;
    s.binds = &vk_particle_binding(); s.bind_count = 1;
    s.attrs = vk_particle_attributes().data(); s.attr_count = (uint32_t)vk_particle_attributes().size();
    s.depth_write = false;
    s.blend = Blend::Premultiplied;
    s.color = r->hdr_format;
    PipelineSpec over = s;
    over.pass = SCENE_OVER_PICTURE;
    over.depth_test = false;
    over.depth = VK_FORMAT_UNDEFINED;
    over.resolved = true;
    const uint32_t lit = SCENE_SPOT_SHADOWS | SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES | SCENE_HAZE | SCENE_AIR | SCENE_SMOKE_SHADOW;
    pipes[INTO_PASS] = vk_create_scene_pipeline(r, s, lit);
    pipes[OVER_PICTURE] = vk_create_scene_pipeline(r, over, lit);
    return pipes[INTO_PASS] && pipes[OVER_PICTURE];
}

bool allocate_sets(dai_renderer *r, dai_particle_pass *p) {
    const std::vector<VkDescriptorSetLayout> layouts(FRAMES_IN_FLIGHT * WAYS, r->mat_dsl);
    VkDescriptorSetAllocateInfo ai{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    ai.descriptorPool = r->mat_pool;
    ai.descriptorSetCount = (uint32_t)layouts.size(); ai.pSetLayouts = layouts.data();
    return vkAllocateDescriptorSets(r->dev, &ai, p->sets[0]) == VK_SUCCESS;
}

dai_texture upload(dai_renderer *r, const daiparticles::Picture &picture) {
    return dai_render_texture_create(r, picture.rgba.data(), picture.width, picture.height, DAI_TEXTURE_VALUES);
}

// Waits for them if they are still being painted.
void take_puffs(dai_renderer *r, dai_particle_pass *p) {
    const daiparticles::PuffPictures puffs = p->coming_puffs.get();
    p->near_sides = upload(r, puffs.near_sides);
    p->other_sides = upload(r, puffs.far_sides);
}

bool any_of_kind(const dai_renderer *r, uint32_t kind) {
    return std::any_of(r->particles.begin(), r->particles.begin() + r->particle_count,
                       [kind](const dai_particle &p) { return p.blend == kind; });
}

VkImageView texture_view(const dai_renderer *r, dai_texture tex) {
    return r->textures[tex < r->textures.size() ? tex : 0].view;
}

VkDescriptorSet write_set(dai_renderer *r, int way, VkImageView scene_depth) {
    const dai_particle_pass *p = r->particle_pass;
    const VkDescriptorSet set = p->sets[r->slot][way];
    vk_write_image_set(r, set, r->tex_sampler, texture_view(r, r->particle_texture), MAP_ATLAS);
    vk_write_image_set(r, set, p->sampler, texture_view(r, p->near_sides), MAP_NEAR_SIDES);
    vk_write_image_set(r, set, p->sampler, texture_view(r, p->other_sides), MAP_OTHER_SIDES);
    vk_write_image_set(r, set, p->sampler, texture_view(r, p->flames), MAP_FLAMES);
    vk_write_image_set(r, set, r->output_sampler, scene_depth, MAP_SCENE_DEPTH);
    return set;
}

// Which pipeline draws a particle: the built in one, or that of the game's effect.
ScenePipeline *pipe_of(const dai_particle_pass *p, uint32_t blend, int way) {
    const size_t effect = blend - (uint32_t)DAI_BLEND_FIRST_EFFECT;
    return blend >= DAI_BLEND_FIRST_EFFECT && effect < p->effects.size() ? p->effects[effect]->pipes[way] : p->pipes[way];
}

// The particles come sorted back to front, so each stretch of one kind is a draw of its own.
void draw(dai_renderer *r, int way, VkDescriptorSet set, const float view[4], uint32_t frame_offset) {
    const dai_particle_pass *p = r->particle_pass;
    const VkDeviceSize start = 0;
    ParticlePush push{};
    std::copy_n(r->particle_atlas, 3, push.atlas);
    std::copy_n(view, 4, push.view);
    for (uint32_t first = 0, end = 0; first < r->particle_count; first = end) {
        ScenePipeline *pipe = pipe_of(p, r->particles[first].blend, way);
        for (end = first + 1; end < r->particle_count && pipe_of(p, r->particles[end].blend, way) == pipe;) ++end;
        if (!vk_bind_scene_pipeline(r, pipe)) continue;
        if (way == OVER_PICTURE)
            vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &frame_offset);
        vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1, &set, 0, nullptr);
        vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdBindVertexBuffers(r->cmd, 0, 1, &r->frame->particles.buf, &start);
        vkCmdDraw(r->cmd, 6, end - first, 0, first);
    }
}

void sampled_to_target(dai_renderer *r, VkImage image) {
    vk_barrier(r->cmd, image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
}

void begin_over(dai_renderer *r, const Image &lit) {
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = lit.view; color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { r->width, r->height } };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &ri);
}

} // namespace

const VkVertexInputBindingDescription &vk_particle_binding() {
    static const VkVertexInputBindingDescription binding{ 0, sizeof(dai_particle), VK_VERTEX_INPUT_RATE_INSTANCE };
    return binding;
}

const std::vector<VkVertexInputAttributeDescription> &vk_particle_attributes() {
    static_assert(offsetof(dai_particle, softness) == offsetof(dai_particle, axis) + 12 &&
                  offsetof(dai_particle, seed) == offsetof(dai_particle, age) + 8, "each is read as one vector");
    static const std::vector<VkVertexInputAttributeDescription> attributes = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, position) },
        { 1, 0, VK_FORMAT_R32_SFLOAT, offsetof(dai_particle, size) },
        { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, color) },
        { 3, 0, VK_FORMAT_R32_SFLOAT, offsetof(dai_particle, alpha) },
        { 4, 0, VK_FORMAT_R32_SFLOAT, offsetof(dai_particle, rotation) },
        { 5, 0, VK_FORMAT_R32_UINT, offsetof(dai_particle, blend) },
        { 6, 0, VK_FORMAT_R32_UINT, offsetof(dai_particle, frame) },
        { 7, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_particle, axis) },
        { 8, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, age) },
        { 9, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, velocity) },
    };
    return attributes;
}

bool vk_particles_init(dai_renderer *r) {
    dai_particle_pass *p = r->particle_pass = new dai_particle_pass();
    p->sampler = vk_smooth_sampler(r);
    return p->sampler && allocate_sets(r, p) && build_pipelines(r, "particle.frag.spv", p->pipes);
}

void vk_particles_destroy(dai_renderer *r) {
    if (!r->particle_pass) return;
    for (ScenePipeline *&pipe : r->particle_pass->pipes) vk_destroy_scene_pipeline(r, &pipe);
    for (auto &effect : r->particle_pass->effects)
        for (ScenePipeline *&pipe : effect->pipes) vk_destroy_scene_pipeline(r, &pipe);
    if (r->particle_pass->sampler) vkDestroySampler(r->dev, r->particle_pass->sampler, nullptr);
    delete r->particle_pass;
    r->particle_pass = nullptr;
}

bool vk_particles_take_expected(dai_renderer *r) {
    dai_particle_pass *p = r->particle_pass;
    const auto painting = [](const auto &coming) {
        return coming.valid() && coming.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
    };
    if (painting(p->coming_puffs) || painting(p->coming_flames)) return false;
    if (p->coming_puffs.valid()) take_puffs(r, p);
    if (p->coming_flames.valid()) p->flames = upload(r, p->coming_flames.get());
    return true;
}

void vk_particles_prepare(dai_renderer *r) {
    dai_particle_pass *p = r->particle_pass;
    if (!p->near_sides && any_of_kind(r, DAI_BLEND_SMOKE)) {
        dai_render_particles_expect(r, DAI_BLEND_SMOKE);
        take_puffs(r, p);
    }
    if (!p->flames && any_of_kind(r, DAI_BLEND_FLAME)) {
        dai_render_particles_expect(r, DAI_BLEND_FLAME);
        p->flames = upload(r, p->coming_flames.get());
    }
}

extern "C" void dai_render_particles_expect(dai_renderer *r, int blend) {
    dai_particle_pass *p = r ? r->particle_pass : nullptr;
    if (!p) return;
    if (blend == DAI_BLEND_SMOKE && !p->near_sides && !p->coming_puffs.valid())
        p->coming_puffs = std::async(std::launch::async, daiparticles::kept_puff_pictures);
    if (blend == DAI_BLEND_FLAME && !p->flames && !p->coming_flames.valid())
        p->coming_flames = std::async(std::launch::async, daiparticles::kept_flame_pictures);
}

int vk_particle_effect_index(const dai_renderer *r, const std::string &key) {
    const auto &effects = r->particle_pass->effects;
    for (size_t i = 0; i < effects.size(); ++i)
        if (effects[i]->key == key) return (int)i;
    return -1;
}

int vk_particle_effect_build(dai_renderer *r, const std::string &key) {
    dai_particle_pass *p = r->particle_pass;
    int index = vk_particle_effect_index(r, key);
    if (index < 0) {
        index = (int)p->effects.size();
        p->effects.push_back(std::make_unique<GameEffect>());
        p->effects.back()->key = key;
    }
    GameEffect &effect = *p->effects[index];
    vkDeviceWaitIdle(r->dev);
    for (ScenePipeline *&pipe : effect.pipes) vk_destroy_scene_pipeline(r, &pipe);
    return build_pipelines(r, effect.key.c_str(), effect.pipes) ? index : -1;
}

void vk_particles_draw(dai_renderer *r) {
    if (!r->particle_count) return;
    const float unused[4] = {};
    draw(r, INTO_PASS, write_set(r, INTO_PASS, texture_view(r, 0)), unused, 0);
}
void vk_particles_draw_over(dai_renderer *r, const Image &lit) {
    const VkDescriptorSet set = write_set(r, OVER_PICTURE, vk_effects_depth(r));
    sampled_to_target(r, lit.image);
    begin_over(r, lit);
    for (int view = 0; view < vk_view_count(r); ++view) {
        float rect[4];
        if (!vk_set_view_rect(r, view)) continue;
        vk_view_pixels(r, view, rect);
        draw(r, OVER_PICTURE, set, rect, (uint32_t)view * r->ubo_stride);
    }
    vkCmdEndRendering(r->cmd);
    vk_color_to_sampled(r, lit.image);
}
