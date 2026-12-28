// What lies on surfaces (include/dai_decals.h): every lit pixel looks up the decals near it and
// lays them on before it is lit (shaders/include/decals.glsl).
#ifndef DAI_RHI_VULKAN_DECALS_HPP
#define DAI_RHI_VULKAN_DECALS_HPP

#include "rhi_vulkan.hpp"

bool vk_decals_init(dai_renderer *r);       // set 0 needs something to read even without any
void vk_decals_destroy(dai_renderer *r);
// Uploads them for this frame. Returns the ScenePassBits it needs.
uint32_t vk_decals_prepare(dai_renderer *r);
void vk_decals_record(dai_renderer *r);     // copies new pictures; outside of any pass

#endif
