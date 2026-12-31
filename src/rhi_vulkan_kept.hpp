// A world that stands still is drawn once and shown again under new overlays.
#ifndef DAI_RHI_VULKAN_KEPT_HPP
#define DAI_RHI_VULKAN_KEPT_HPP

#include "rhi_vulkan_frame.hpp"

// Before the output pass of a frame: remembers what it is going to show. `smoothed` is null
// without edge smoothing; then the tone mapped world gets an image of its own.
void vk_kept_choose(dai_renderer *r, const LitPicture &lit, const Image *smoothed, SourceState state);

#endif
