// The grain of traced rays, taken out of a gathered picture (rhi_vulkan_gather.cpp).
// A few frames cannot draw all a rough surface mirrors; what is left is noise.
//
//   vk_denoise_collect   with each frame, after its scene pass: how much the
//                        frames of a pixel disagree
//   vk_denoise_record    after the last: averages where that says it is noise
#ifndef DAI_RHI_VULKAN_DENOISE_HPP
#define DAI_RHI_VULKAN_DENOISE_HPP

#include "rhi_vulkan_effects.hpp"

// Whether the gathered picture being drawn is filtered: effects `denoise`, with
// traced reflections, four frames or more and no rain.
bool vk_denoises(const dai_renderer *r);

// `scene` is this frame before any effect, ready to sample.
void vk_denoise_collect(dai_renderer *r, const Image &scene);

// The picture stored as `sum` was, ready to sample.
const Image *vk_denoise_record(dai_renderer *r, const Image &sum);

#endif
