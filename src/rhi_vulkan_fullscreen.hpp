// One fullscreen pass: every screen space effect is this shape, so it is
// written once - several copies of the same rendering info is where a wrong
// extent hides.
#ifndef DAI_RHI_VULKAN_FULLSCREEN_HPP
#define DAI_RHI_VULKAN_FULLSCREEN_HPP

#include "rhi_vulkan.hpp"

struct FullscreenPass {
    VkImageView target = VK_NULL_HANDLE;    // in COLOR_ATTACHMENT_OPTIMAL
    VkRect2D area{};                        // the rest of the target is untouched
    VkPipeline pipe = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    uint32_t first_set = 0;
    const VkDescriptorSet *sets = nullptr;
    uint32_t set_count = 0;
    const uint32_t *dynamic_offset = nullptr;   // one, for the frame uniforms
    VkShaderStageFlags push_stages = VK_SHADER_STAGE_FRAGMENT_BIT;
    const void *push = nullptr;
    uint32_t push_size = 0;
    bool adds = false;                      // to what the target holds
};

void vk_fullscreen_pass(dai_renderer *r, const FullscreenPass &pass);

// Points a binding of `set` at an image that is sampled. The set must belong to
// the current frame slot, or no frame may be in flight.
void vk_write_image_set(dai_renderer *r, VkDescriptorSet set, VkSampler sampler, VkImageView view,
                        uint32_t binding = 0);

// The transitions between such passes. The old contents are dropped when an image
// becomes a target, unless it goes back to being one.
void vk_color_to_target(dai_renderer *r, VkImage image);
void vk_color_back_to_target(dai_renderer *r, VkImage image);
void vk_color_to_sampled(dai_renderer *r, VkImage image);

#endif
