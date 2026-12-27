// The textures of the live probe grid: an atlas the probe pass draws into and
// the four volumes the lit shaders read, copied from it.
#ifndef DAI_RHI_VULKAN_BOUNCE_IMAGES_HPP
#define DAI_RHI_VULKAN_BOUNCE_IMAGES_HPP

#include "rhi_vulkan_bounce_grid.hpp"
#include "rhi_vulkan_image.hpp"

const int PROBE_IMAGES = 4;     // red, green, blue, walls

struct ProbeImages {
    Image atlas[PROBE_IMAGES];      // x = probe x, y = slice z * count y + probe y
    Image volume[PROBE_IMAGES];
    VkSampler sampler = VK_NULL_HANDLE;
};

bool vk_probe_images_create(dai_renderer *r, const ProbeLevel &largest, ProbeImages *out);
void vk_probe_images_destroy(dai_renderer *r, ProbeImages *images);
void vk_probe_images_bind(dai_renderer *r, const ProbeImages &images);
// Around the pass that draws `area` of the atlas, the second one also copies it
// into the slices [first, first + slices) of the volumes.
void vk_probe_atlas_to_target(dai_renderer *r, const ProbeImages &images);
void vk_probe_atlas_publish(dai_renderer *r, const ProbeImages &images, const ProbeGrid &grid, int first, int slices);

#endif
