// The scene drawn with fewer pixels than the picture has (docs/RENDERING.md, "Resolution"):
// what a small GPU spends goes with the number of pixels, and half of them, magnified well,
// are missed less than half of the pictures. Overlays always have the size of the picture.
#ifndef DAI_RHI_VULKAN_RESOLUTION_HPP
#define DAI_RHI_VULKAN_RESOLUTION_HPP

#include "rhi_vulkan.hpp"

// The size the scene of the next frame is drawn with. After r->active is known.
VkExtent2D vk_scene_extent(const dai_renderer *r);
inline bool vk_magnifies(const dai_renderer *r) { return r->width != r->shown.width || r->height != r->shown.height; }

// A frame of the scene took this long: finds the size this GPU has the time for.
void vk_resolution_learn(dai_renderer *r, double gpu_ms);

// The tone mapped scene and the overlays into color_rt, in place of the output pass.
bool vk_magnify_ready(dai_renderer *r);
void vk_magnify_record(dai_renderer *r, VkImageView picture);
void vk_magnify_destroy(dai_renderer *r);

#endif
