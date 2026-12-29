// Motion blur (dai_render_motion, the effect motion_blur): how far each pixel has moved
// since the last frame, and the smear this leaves while the shutter is open.
//
//   vk_motion_uniforms    where the camera was
//   vk_motion_has_moved   what the draw list keeps apart
//   vk_motion_ways        the way of every pixel, and the longest around it
//   vk_motion_smear       the pass over the lit scene
#ifndef DAI_RHI_VULKAN_MOTION_HPP
#define DAI_RHI_VULKAN_MOTION_HPP

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"

// Whether this frame gets any. The renderer's own pictures in between do not.
bool vk_motion_on(const dai_renderer *r);
// Pixels along a side of the blocks that know the longest way around them.
uint32_t vk_motion_tile(const dai_renderer *r);
// The pipeline for what moves by itself, made when it is first needed.
bool vk_motion_ensure(dai_renderer *r);
bool vk_motion_build(dai_renderer *r);      // whether or not anything blurs yet

// Remembers the camera for the next frame.
void vk_motion_uniforms(dai_renderer *r, FrameUBO *u);
// Whether thing `i` of this frame stood, or bent, differently in the last.
bool vk_motion_has_moved(const dai_renderer *r, const dai_render_instance &now, uint32_t i);

void vk_motion_ways(dai_renderer *r, const MovingThings &moving);
EffectRun vk_motion_smear(dai_renderer *r);
// The frame is drawn: what the host said was about it alone.
void vk_motion_next(dai_renderer *r);

#endif
