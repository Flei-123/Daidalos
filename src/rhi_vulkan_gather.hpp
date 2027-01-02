// One picture out of many frames, taken the way a camera takes it: light falls on it
// for a while and through a lens that is wide (dai_render_gather in include/dai_render.h).
//
//   vk_gather_camera    where this frame looks from
//   vk_effects_record   the frame, still linear light
//   vk_gather_record    joins the sum; the last frame goes on with all of it
#ifndef DAI_RHI_VULKAN_GATHER_HPP
#define DAI_RHI_VULKAN_GATHER_HPP

#include "rhi_vulkan.hpp"

// Whether the frame being drawn is one of several. The renderer's own pictures in
// between, for reflections and displays, are not.
bool vk_gathers(const dai_renderer *r);

// What the picture of so many frames needs no more: its edges come out smooth.
void vk_gather_adapt(const dai_renderer *r, dai_effects *fx);
// Whether they do so without multisampling. Also true for the pictures in between:
// another number of samples would rebuild every target.
bool vk_gather_smooths(const dai_renderer *r);

// Moves the camera beside part of a pixel and to another spot of the lens.
void vk_gather_camera(const dai_renderer *r, Viewpoint *camera);
// Where this frame looks beside the middle of the pixel. Over all frames of a picture
// these have no mean, a spread of 1 each way and nothing in common between the ways.
void vk_gather_shift(const dai_renderer *r, float shift[2]);
// The most light of one frame's pixel that counts in full for the picture.
float vk_gather_brightest(const dai_renderer *r);
// The part of its picture that a frame is, by which the shaders share out their samples
// (samples_here() in shaders/include/frame.glsl); 1 for a frame alone.
float vk_gather_share(const dai_renderer *r);
// How much of the blur behind and before the focus each frame draws itself, so that a
// few of them already make a smooth one; 1 for a picture of a single frame.
float vk_gather_blur_share(const dai_renderer *r);

// Adds the lit scene. Null until the last frame, then the whole picture, ready to sample,
// its grain filtered out where vk_denoises() (rhi_vulkan_denoise.hpp).
const Image *vk_gather_record(dai_renderer *r, const Image &lit);

// Of the sum: it has to take blending, and filtering for the glow.
VkFormat vk_pick_sum_format(VkPhysicalDevice phys);

#endif
