// Light bounced live (dai_effects.bounce): the probe grid that baked light
// leaves behind, filled every frame by rays (shaders/bounce.frag).
#ifndef DAI_RHI_VULKAN_BOUNCE_HPP
#define DAI_RHI_VULKAN_BOUNCE_HPP

#include "rhi_vulkan.hpp"

bool vk_bounce_active(const dai_renderer *r);
// Places the grid and binds it, or puts the baked probes back. Returns the
// ScenePassBits this frame is to be drawn with. `rays_ready`: vk_rays_prepare ran.
uint32_t vk_bounce_prepare(dai_renderer *r, bool rays_ready);
// Computes this frame's share of the probes. Outside of any pass, after the
// shadow maps.
void vk_bounce_record(dai_renderer *r);
void vk_bounce_uniforms(const dai_renderer *r, FrameUBO *u);
// While a still picture is drawn the probes are computed once, from nothing: the
// picture must not depend on what was drawn before it.
void vk_bounce_still(dai_renderer *r, bool still);
void vk_bounce_again(dai_renderer *r);      // the next frame works out all light anew
void vk_bounce_unbound(dai_renderer *r);    // set 0 points at the baked probes again
void vk_bounce_destroy(dai_renderer *r);

#endif
