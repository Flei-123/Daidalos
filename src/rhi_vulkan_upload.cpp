#include "rhi_vulkan_upload.hpp"
#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

// Loading a level takes far more than any frame after it; that much is given back.
const VkDeviceSize KEPT_STAGING = 16u << 20;
const VkDeviceSize SMALLEST_RESERVED = 64u << 10;

bool fill_staging(dai_renderer *r, GpuBuffer *staging) {
    size_t total = 0;
    for (const PendingUpload &u : r->uploads) total += u.bytes.size();
    if (staging->size > KEPT_STAGING) vk_free_buffer(r, staging);
    if (!vk_frame_reserve(r, staging, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, total)) return false;
    uint8_t *to = static_cast<uint8_t *>(staging->mapped);
    for (const PendingUpload &u : r->uploads) {
        std::memcpy(to, u.bytes.data(), u.bytes.size());
        to += u.bytes.size();
    }
    return true;
}

// Also between two copies: a range may be filled twice before a frame is drawn.
void wait_for_copy(VkCommandBuffer cmd) {
    VkMemoryBarrier2 written{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    written.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    written.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    written.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    written.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &written;
    vkCmdPipelineBarrier2(cmd, &d);
}

// A frame still on its way may be reading what is about to be overwritten.
void wait_for_readers(VkCommandBuffer cmd) {
    VkMemoryBarrier2 read{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    read.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    read.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &read;
    vkCmdPipelineBarrier2(cmd, &d);
}

} // namespace

bool vk_make_card_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage, GpuBuffer *out) {
    return vk_make_buffer(r, size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, out,
                          false);
}

bool vk_reserve_card_buffer(dai_renderer *r, GpuBuffer *b, VkDeviceSize bytes, VkBufferUsageFlags usage) {
    if (b->size >= bytes) return true;
    VkDeviceSize size = SMALLEST_RESERVED;
    while (size < bytes) size *= 2;
    vk_free_buffer(r, b);
    return vk_make_card_buffer(r, size, usage, b);
}

void vk_upload(dai_renderer *r, const GpuBuffer &to, VkDeviceSize at, const void *data, size_t bytes) {
    if (!bytes) return;
    const uint8_t *from = static_cast<const uint8_t *>(data);
    r->uploads.push_back({ to.buf, at, std::vector<uint8_t>(from, from + bytes) });
}

bool vk_make_filled_buffer(dai_renderer *r, const void *data, size_t bytes, VkBufferUsageFlags usage, GpuBuffer *out) {
    if (!vk_make_card_buffer(r, bytes, usage, out)) return false;
    vk_upload(r, *out, 0, data, bytes);
    return true;
}

void vk_uploads_record(dai_renderer *r) {
    if (r->uploads.empty()) return;
    GpuBuffer *staging = &r->frame->staging;
    if (!fill_staging(r, staging)) {
        std::snprintf(r->err, sizeof(r->err), "no memory to upload buffers");
        return;     // they stay pending for the next frame
    }
    wait_for_readers(r->cmd);
    VkDeviceSize from = 0;
    for (const PendingUpload &u : r->uploads) {
        const VkBufferCopy region{ from, u.at, u.bytes.size() };
        vkCmdCopyBuffer(r->cmd, staging->buf, u.to, 1, &region);
        wait_for_copy(r->cmd);
        from += u.bytes.size();
    }
    r->uploads.clear();
}

void vk_uploads_forget(dai_renderer *r, VkBuffer buffer) {
    r->uploads.erase(std::remove_if(r->uploads.begin(), r->uploads.end(),
                                    [buffer](const PendingUpload &u) { return u.to == buffer; }),
                     r->uploads.end());
}
