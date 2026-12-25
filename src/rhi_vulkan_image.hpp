// Images that are not frame sized: arrays, volumes and cubes, filled from memory
// or rendered into. Plain 2D surface textures are rhi_vulkan_texture.cpp.
#ifndef DAI_RHI_VULKAN_IMAGE_HPP
#define DAI_RHI_VULKAN_IMAGE_HPP

#include "rhi_vulkan.hpp"

struct ImageSpec {
    VkImageViewType type = VK_IMAGE_VIEW_TYPE_2D;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    uint32_t width = 1, height = 1, depth = 1;
    uint32_t layers = 1, mips = 1;      // a cube counts as six layers
    VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
};

// Memory and a view of the whole image. false leaves `out` empty.
bool vk_image_create(dai_renderer *r, const ImageSpec &spec, Image *out);
// Level 0 of every layer, tightly packed. Leaves the image ready to be sampled.
bool vk_image_fill(dai_renderer *r, const ImageSpec &spec, const Image &image, const void *bytes, size_t size);
void vk_image_destroy(dai_renderer *r, Image *image);
// Whether this GPU can blit the texture into an image of another size.
bool vk_can_shrink(const dai_renderer *r, const TextureEntry &texture);
// Smooth within and between levels, clamped at the top and bottom edge.
VkSampler vk_smooth_sampler(dai_renderer *r, VkSamplerAddressMode sideways = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);

// A command buffer for work outside a frame; submit waits until it is done.
VkCommandBuffer vk_one_shot_begin(dai_renderer *r);
void vk_one_shot_submit(dai_renderer *r, VkCommandBuffer cb);

// While it lives, whatever records into the frame's command buffer runs outside
// a frame; the end of the scope submits it and waits.
class OutsideFrame {
public:
    explicit OutsideFrame(dai_renderer *r) : r_(r), frame_(r->cmd) { r->cmd = vk_one_shot_begin(r); }
    ~OutsideFrame() { vk_one_shot_submit(r_, r_->cmd); r_->cmd = frame_; }
    OutsideFrame(const OutsideFrame &) = delete;
    OutsideFrame &operator=(const OutsideFrame &) = delete;

private:
    dai_renderer *r_;
    VkCommandBuffer frame_;
};

// Every level and layer of an image from one layout to another.
void vk_image_transition(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to);

#endif
