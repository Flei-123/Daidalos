// Pictures of the surroundings for smooth surfaces (include/dai_reflection_probes.h).
//
//   rhi_vulkan_reflection_probes.cpp   takes them and hands them to the shaders
//   rhi_vulkan_reflection_filter.cpp   blurs one for every roughness
#ifndef DAI_RHI_VULKAN_REFLECTION_PROBES_HPP
#define DAI_RHI_VULKAN_REFLECTION_PROBES_HPP

#include "rhi_vulkan_image.hpp"

// Sharp at level 0, fully rough at the last. More levels would only add ones a
// few texels wide, whose corners show.
const uint32_t kReflectionLevels = 6;
const uint32_t kCubeFaces = 6;
const VkFormat kRawFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

struct ReflectionFilter {
    Image raw;                  // the cube as it was drawn
    uint32_t size = 0;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
};

bool vk_reflection_filter_create(dai_renderer *r, uint32_t size, ReflectionFilter *out);
void vk_reflection_filter_destroy(dai_renderer *r, ReflectionFilter *f);
// From the six drawn faces, level 0 of `raw` in GENERAL, to cube number `index`
// of `pictures`.
bool vk_reflection_filter_run(dai_renderer *r, const ReflectionFilter &f, const Image &pictures, uint32_t index);

#endif
