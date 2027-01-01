// Low level GPU objects every pass needs: buffers, images, barriers and shader
// modules. One copy, so the memory type search and where shaders
// come from cannot drift between passes.

#include "rhi_vulkan.hpp"
#include "dai_file.hpp"
#include "dai_shaders_embed.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

uint32_t vk_find_mem(VkPhysicalDevice p, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(p, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

bool vk_make_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage,
                    VkMemoryPropertyFlags props, GpuBuffer *out, bool map) {
    VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = size; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(r->dev, &bi, nullptr, &out->buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetBufferMemoryRequirements(r->dev, out->buf, &req);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, props);
    if (ai.memoryTypeIndex == UINT32_MAX) return false;
    VkMemoryAllocateFlagsInfo addressed{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO };
    addressed.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) ai.pNext = &addressed;
    if (vkAllocateMemory(r->dev, &ai, nullptr, &out->mem) != VK_SUCCESS) return false;
    if (vkBindBufferMemory(r->dev, out->buf, out->mem, 0) != VK_SUCCESS) return false;
    out->size = size;
    if (map && vkMapMemory(r->dev, out->mem, 0, size, 0, &out->mapped) != VK_SUCCESS) return false;
    return true;
}

bool vk_make_mapped_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage,
                           VkMemoryPropertyFlags preferred, GpuBuffer *out) {
    if (vk_make_buffer(r, size, usage, HOST_MEMORY | preferred, out, true)) return true;
    vk_free_buffer(r, out);
    return vk_make_buffer(r, size, usage, HOST_MEMORY, out, true);
}

void vk_read_buffer(const GpuBuffer &from, void *to, size_t bytes) { std::memcpy(to, from.mapped, bytes); }

void vk_free_buffer(dai_renderer *r, GpuBuffer *b) {
    if (!b->buf) return;
    vk_uploads_forget(r, b->buf);
    if (b->mapped) { vkUnmapMemory(r->dev, b->mem); b->mapped = nullptr; }
    vkDestroyBuffer(r->dev, b->buf, nullptr);
    if (b->mem) vkFreeMemory(r->dev, b->mem, nullptr);
    b->buf = VK_NULL_HANDLE; b->mem = VK_NULL_HANDLE; b->size = 0;
}

void vk_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect,
                VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess, uint32_t layers) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = srcStage; b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage; b.dstAccessMask = dstAccess;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = { aspect, 0, 1, 0, layers };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

bool make_image(dai_renderer *r, uint32_t w, uint32_t h, VkFormat fmt, VkSampleCountFlagBits samples,
                VkImageUsageFlags usage, VkImageAspectFlags aspect,
                VkImage *img, VkDeviceMemory *mem, VkImageView *view) {
    VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt;
    ii.extent = { w, h, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = samples;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->dev, &ii, nullptr, img) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetImageMemoryRequirements(r->dev, *img, &req);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX) return false;
    if (vkAllocateMemory(r->dev, &ai, nullptr, mem) != VK_SUCCESS) return false;
    if (vkBindImageMemory(r->dev, *img, *mem, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = *img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    return vkCreateImageView(r->dev, &vi, nullptr, view) == VK_SUCCESS;
}

static bool read_spv(const std::string &path, std::vector<uint32_t> *code) {
    std::vector<uint8_t> file;
    if (!daifile::read(path.c_str(), &file) || file.empty()) return false;
    code->assign((file.size() + 3) / 4, 0);
    std::memcpy(code->data(), file.data(), file.size());
    return true;
}

// The shaders are part of the program: it has to run anywhere, whatever lies in the folder it
// is started from. A `shaders` folder of another version there once turned a game black.
// Files are used only where DAI_SHADER_DIR names their folder.
static bool find_spv(const dai_renderer *r, const char *name, std::vector<uint32_t> *code) {
    const auto own = r->game_shaders.find(name);
    if (own != r->game_shaders.end()) { *code = own->second; return true; }
    const char *chosen = std::getenv("DAI_SHADER_DIR");
    if (chosen && read_spv(std::string(chosen) + "/" + name, code)) return true;
    for (int i = 0; i < dai_embedded_shaders_count; ++i) {
        const dai_embedded_shader &e = dai_embedded_shaders[i];
        if (std::strcmp(e.name, name) != 0) continue;
        code->assign(((size_t)e.size + 3) / 4, 0);
        std::memcpy(code->data(), e.data, e.size);
        return true;
    }
    return false;
}

VkShaderModule load_module(dai_renderer *r, const char *name, bool *ok) {
    std::vector<uint32_t> code;
    const bool got = find_spv(r, name, &code);
    if (!got) { *ok = false; return VK_NULL_HANDLE; }
    VkShaderModuleCreateInfo si{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    si.codeSize = code.size() * 4; si.pCode = code.data();
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(r->dev, &si, nullptr, &m) != VK_SUCCESS) *ok = false;
    return m;
}
