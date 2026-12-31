#include "rhi_vulkan_image.hpp"

#include "rhi_vulkan_texture_upload.hpp"

bool vk_image_create(dai_renderer *r, const ImageSpec &s, Image *out) {
    *out = Image();
    const bool volume = s.type == VK_IMAGE_VIEW_TYPE_3D;
    const bool cube = s.type == VK_IMAGE_VIEW_TYPE_CUBE || s.type == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.flags = cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
    ii.imageType = volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ii.format = s.format;
    ii.extent = { s.width, s.height, s.depth };
    ii.mipLevels = s.mips; ii.arrayLayers = s.layers;
    ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = s.usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->dev, &ii, nullptr, &out->image) != VK_SUCCESS) return false;

    VkMemoryRequirements need;
    vkGetImageMemoryRequirements(r->dev, out->image, &need);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = need.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, need.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = out->image; vi.viewType = s.type; vi.format = s.format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, s.mips, 0, s.layers };
    if (ai.memoryTypeIndex != UINT32_MAX && vkAllocateMemory(r->dev, &ai, nullptr, &out->mem) == VK_SUCCESS &&
        vkBindImageMemory(r->dev, out->image, out->mem, 0) == VK_SUCCESS &&
        vkCreateImageView(r->dev, &vi, nullptr, &out->view) == VK_SUCCESS) return true;
    vk_image_destroy(r, out);
    return false;
}

void vk_image_destroy(dai_renderer *r, Image *image) {
    if (image->view) vkDestroyImageView(r->dev, image->view, nullptr);
    if (image->image) vkDestroyImage(r->dev, image->image, nullptr);
    if (image->mem) vkFreeMemory(r->dev, image->mem, nullptr);
    *image = Image();
}

VkSampler vk_smooth_sampler(dai_renderer *r, VkSamplerAddressMode sideways) {
    VkSamplerCreateInfo s{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    s.maxLod = VK_LOD_CLAMP_NONE;
    s.addressModeU = sideways;
    s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler out = VK_NULL_HANDLE;
    vkCreateSampler(r->dev, &s, nullptr, &out);
    return out;
}

VkCommandBuffer vk_one_shot_begin(dai_renderer *r) {
    VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    ai.commandPool = r->pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
    VkCommandBuffer cb = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(r->dev, &ai, &cb);
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cb, &bi);
    return cb;
}

void vk_one_shot_submit(dai_renderer *r, VkCommandBuffer cb) {
    vk_texture_uploads_finish(r);
    vkEndCommandBuffer(cb);
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1; si.pCommandBuffers = &cb;
    vkQueueSubmit(r->queue, 1, &si, VK_NULL_HANDLE);
    vkQueueWaitIdle(r->queue);
    vkFreeCommandBuffers(r->dev, r->pool, 1, &cb);
}

bool vk_can_shrink(const dai_renderer *r, const TextureEntry &texture) {
    if (!texture.image) return false;
    VkFormatProperties p{};
    vkGetPhysicalDeviceFormatProperties(r->phys, texture.format, &p);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    return (p.optimalTilingFeatures & need) == need;
}

// Only used outside a frame, where waiting for everything costs nothing.
void vk_image_transition(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = b.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

bool vk_image_fill(dai_renderer *r, const ImageSpec &s, const Image &image, const void *bytes, size_t size) {
    GpuBuffer staging{};
    if (!vk_make_buffer(r, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        HOST_MEMORY, &staging, true)) {
        vk_free_buffer(r, &staging);
        return false;
    }
    std::memcpy(staging.mapped, bytes, size);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, s.layers };
    region.imageExtent = { s.width, s.height, s.depth };
    VkCommandBuffer cb = vk_one_shot_begin(r);
    vk_image_transition(cb, image.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    vkCmdCopyBufferToImage(cb, staging.buf, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    vk_image_transition(cb, image.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_one_shot_submit(r, cb);
    vk_free_buffer(r, &staging);
    return true;
}
