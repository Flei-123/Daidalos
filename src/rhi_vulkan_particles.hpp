// Particles on the GPU: what they look like (rhi_vulkan_particles.cpp) and the
// shadow their smoke throws (rhi_vulkan_smoke_shadow.cpp).
#ifndef DAI_RHI_VULKAN_PARTICLES_HPP
#define DAI_RHI_VULKAN_PARTICLES_HPP

#include "rhi_vulkan_frame.hpp"

const VkVertexInputBindingDescription &vk_particle_binding();
const std::vector<VkVertexInputAttributeDescription> &vk_particle_attributes();

// Built with the renderer; the pictures of smoke and flames when either is expected
// (dai_render_particles_expect) or drawn.
bool vk_particles_init(dai_renderer *r);
void vk_particles_destroy(dai_renderer *r);
// Before anything of the frame is recorded.
// Uploads the pictures asked for ahead; false while a thread still paints them.
bool vk_particles_take_expected(dai_renderer *r);
void vk_particles_prepare(dai_renderer *r);

// Into the pass that is open, against its depth: for mirrored views.
void vk_particles_draw(dai_renderer *r);
// Over the finished scene, a sampled picture that stays one. Its depth has to be
// readable (vk_effects_depth): particles fade where they come near a surface.
void vk_particles_draw_over(dai_renderer *r, const Image &lit);

// A game's particle shader (rhi_vulkan_particle_effects.cpp). `key` names its code in
// r->game_shaders; building it again replaces the pipelines. -1 = not built.
int vk_particle_effect_index(const dai_renderer *r, const std::string &key);
int vk_particle_effect_build(dai_renderer *r, const std::string &key);

bool vk_smoke_shadow_init(dai_renderer *r);
void vk_smoke_shadow_destroy(dai_renderer *r);
// Looks from the sun at the smoke of this frame, if there is any.
void vk_smoke_shadow_fit(dai_renderer *r, ShadowSetup *out);
void vk_smoke_shadow_record(dai_renderer *r);

#endif
