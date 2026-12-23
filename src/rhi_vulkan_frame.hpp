// What the parts of one frame hand to each other.
#ifndef DAI_RHI_VULKAN_FRAME_HPP
#define DAI_RHI_VULKAN_FRAME_HPP

#include "rhi_vulkan.hpp"

// One instanced draw call: `count` instances of a mesh starting at `first` in
// the instance buffer.
struct DrawRange { uint32_t mesh, material, first, count; };

struct ShadowSetup {
    float splits[DAI_SHADOW_CASCADES + 1];
    Mat4  lightvp[DAI_SHADOW_CASCADES];
};

struct DrawList {
    std::vector<DrawRange> shadow[DAI_SHADOW_CASCADES];   // what casts into each cascade
    std::vector<DrawRange> color;    // what the camera sees
    std::vector<DrawRange> mirror;   // what the water mirrors
    uint32_t casters = 0;            // instances that cast at all
    uint64_t caster_hash[DAI_SHADOW_CASCADES] = {};       // tells the cache whether any moved
};

// src/rhi_vulkan_draw_list.cpp: cull, pick levels of detail, sort into the
// instance buffer.
// `mirror` is the reflected camera, null when nothing is mirrored.
bool vk_build_draw_list(dai_renderer *r, const dai_render_instance *inst, uint32_t count,
                        const ShadowSetup &shadow, const Mat4 *mirror, DrawList *out);

// src/rhi_vulkan_shadow.cpp
void vk_shadow_fit(const dai_renderer *r, float aspect, ShadowSetup *out);
// Records every cascade that changed and returns how many those were.
uint32_t vk_shadow_record(dai_renderer *r, const DrawList &draws, const ShadowSetup &setup);

// Viewport and scissor of a world view. false = this view draws nothing.
bool vk_set_view_rect(dai_renderer *r, int view);
int  vk_view_count(const dai_renderer *r);
void vk_set_full_viewport(VkCommandBuffer cb, uint32_t w, uint32_t h);

#endif
