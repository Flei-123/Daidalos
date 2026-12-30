// Daidalos - Vulkan backend, part 3: textures.
//
// Textures are uploaded through a staging buffer, every mip level at once; what
// is in them is decided in rhi_vulkan_texture_load.cpp, what wears them in
// rhi_vulkan_material.cpp.

#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_terrain.hpp"
#include <cstdio>
#include <cstring>

void vk_mip_barrier(VkCommandBuffer cb, VkImage img, uint32_t mip, uint32_t count,
                 VkImageLayout from, VkImageLayout to,
                 VkPipelineStageFlags2 ss, VkAccessFlags2 sa,
                 VkPipelineStageFlags2 ds, VkAccessFlags2 da) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = ss; b.srcAccessMask = sa; b.dstStageMask = ds; b.dstAccessMask = da;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, mip, count, 0, 1 };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

// A new image in device memory, or an entry without a view.
static TextureEntry create_texture_image(dai_renderer *r, VkFormat fmt, uint32_t width, uint32_t height,
                                         uint32_t mips, VkImageUsageFlags drawn_into = 0) {
    TextureEntry t{};
    t.width = width; t.height = height; t.mips = mips;
    t.format = fmt;

    VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt;
    ii.extent = { t.width, t.height, 1 }; ii.mipLevels = t.mips; ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | drawn_into;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->dev, &ii, nullptr, &t.image) != VK_SUCCESS) return t;
    VkMemoryRequirements req; vkGetImageMemoryRequirements(r->dev, t.image, &req);
    VkMemoryAllocateInfo ma{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ma.allocationSize = t.bytes = req.size;
    ma.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(r->dev, &ma, nullptr, &t.mem) != VK_SUCCESS) return t;
    vkBindImageMemory(r->dev, t.image, t.mem, 0);

    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = t.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, t.mips, 0, 1 };
    if (vkCreateImageView(r->dev, &vi, nullptr, &t.view) != VK_SUCCESS) t.view = VK_NULL_HANDLE;
    return t;
}

static bool copy_levels(dai_renderer *r, VkImage image, const void *bytes, size_t size,
                        const std::vector<gputex::Level> &levels) {
    GpuBuffer staging{};
    if (!vk_make_buffer(r, size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                        HOST_MEMORY,
                        &staging, true)) return false;
    std::memcpy(staging.mapped, bytes, size);

    std::vector<VkBufferImageCopy> regions(levels.size());
    for (uint32_t i = 0; i < (uint32_t)levels.size(); ++i) {
        regions[i] = VkBufferImageCopy{};
        regions[i].bufferOffset = levels[i].offset;
        regions[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
        regions[i].imageExtent = { levels[i].w, levels[i].h, 1 };
    }
    const uint32_t mips = (uint32_t)levels.size();
    VkCommandBuffer cb = vk_one_shot_begin(r);
    vk_mip_barrier(cb, image, 0, mips, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(cb, staging.buf, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mips, regions.data());
    vk_mip_barrier(cb, image, 0, mips, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    vk_one_shot_submit(r, cb);
    vk_free_buffer(r, &staging);
    return true;
}

static void free_texture_image(dai_renderer *r, TextureEntry &t) {
    if (t.view) vkDestroyImageView(r->dev, t.view, nullptr);
    if (t.image) vkDestroyImage(r->dev, t.image, nullptr);
    if (t.mem) vkFreeMemory(r->dev, t.mem, nullptr);
    t = TextureEntry{};
}

// Hands out a slot for a finished image.
static dai_texture keep_texture(dai_renderer *r, TextureEntry t) {
    t.version = ++r->content_version;
    if (!r->free_textures.empty()) {
        uint32_t slot = r->free_textures.back();
        r->free_textures.pop_back();
        r->textures[slot] = t;
        return (dai_texture)slot;
    }
    r->textures.push_back(t);
    return (dai_texture)(r->textures.size() - 1);
}

dai_texture vk_texture_create_empty(dai_renderer *r, VkFormat fmt, uint32_t width, uint32_t height, uint32_t mips) {
    TextureEntry t = create_texture_image(r, fmt, width, height, mips, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    if (!t.view) {
        free_texture_image(r, t);
        vk_refuse(r, "texture image failed (out of graphics memory?)");
        return 0;
    }
    return keep_texture(r, t);
}

dai_texture vk_texture_upload(dai_renderer *r, VkFormat fmt, const void *bytes, size_t size,
                              const std::vector<gputex::Level> &levels) {
    TextureEntry t = create_texture_image(r, fmt, levels[0].w, levels[0].h, (uint32_t)levels.size());
    if (!t.view || !copy_levels(r, t.image, bytes, size, levels)) {
        free_texture_image(r, t);
        vk_refuse(r, "texture image failed (out of graphics memory?)");
        return 0;
    }
    return keep_texture(r, t);
}

extern "C" {

void dai_render_texture_destroy(dai_renderer *r, dai_texture tex) {
    if (!r || !tex || tex >= r->textures.size()) return;   // 0 is the default
    TextureEntry &t = r->textures[tex];
    if (!t.image) return;
    // A frame in flight may still be sampling it. This is not a hot path -
    // it runs when a model is unloaded, not per frame.
    vkDeviceWaitIdle(r->dev);
    vk_display_forget_texture(r, tex);
    vk_material_forget_texture(r, tex);
    vk_terrain_forget_texture(r, tex);
    if (t.ui_set) r->spare_sets.push_back(t.ui_set);
    free_texture_image(r, t);
    r->free_textures.push_back(tex);
}

uint32_t dai_render_texture_count(dai_renderer *r) { return r ? (uint32_t)r->textures.size() : 0; }
uint32_t dai_render_texture_live(dai_renderer *r) {
    return r ? (uint32_t)(r->textures.size() - r->free_textures.size()) : 0;
}
uint64_t dai_render_texture_bytes(dai_renderer *r) {
    uint64_t sum = 0;
    if (r) for (const TextureEntry &t : r->textures) sum += t.bytes;
    return sum;
}

} // extern "C"
