// What lamp groups of the baked light look like on the GPU: the header in front
// of the rectangle table and where their pages lie (shaders/include/light_rects.glsl).
#ifndef DAI_RHI_VULKAN_LIGHT_GROUPS_HPP
#define DAI_RHI_VULKAN_LIGHT_GROUPS_HPP

#include "dai_baked_light.h"

#include <cstdint>
#include <vector>

struct VkLightGroupHeader {
    float    factors[DAI_LIGHT_GROUPS];
    uint32_t groups, pages, unused[2];
};

// Every group not named burns at 1.
VkLightGroupHeader vk_light_group_header(const float *factors, uint32_t count, uint32_t groups);
// Header and rectangles as the shader reads them.
std::vector<uint8_t> vk_light_table(const dai_baked_light &l);
// The plain pages, then those of each group.
std::vector<uint32_t> vk_group_pages(const dai_baked_light &l);

#endif
