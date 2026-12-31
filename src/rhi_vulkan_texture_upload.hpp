// The way of a surface texture's bytes into its image. Loading a scene brings hundreds of
// them, so they are copied together: a submit and a wait for each took longer than the
// copies. What is pending goes ahead of the next commands that could read it.
#ifndef DAI_RHI_VULKAN_TEXTURE_UPLOAD_HPP
#define DAI_RHI_VULKAN_TEXTURE_UPLOAD_HPP

#include "gputex/texture_data.hpp"
#include "rhi_vulkan_frames.hpp"

#include <vector>

struct StagingBlock {
    GpuBuffer buffer;
    size_t    used = 0;
};

struct TextureUploads {
    VkCommandBuffer commands = VK_NULL_HANDLE;      // null = nothing is pending
    std::vector<StagingBlock> blocks;
    size_t bytes = 0;
};

// Takes a copy of `bytes`; the image is ready to be sampled by whatever is submitted later.
bool vk_texture_fill(dai_renderer *r, VkImage image, const void *bytes, size_t size, const std::vector<gputex::Level> &levels);
// By everything that submits commands or destroys an image. Waits for the copies.
void vk_texture_uploads_finish(dai_renderer *r);

#endif
