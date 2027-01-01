// The one way into buffers that live in graphics memory.
//
// Memory that is both on the card and mapped is not used for them: many cards
// have 256 MB of it, and what does not fit ends up in host memory without a
// word - every vertex of every pass then crosses the bus.
#ifndef DAI_RHI_VULKAN_UPLOAD_HPP
#define DAI_RHI_VULKAN_UPLOAD_HPP

#include "rhi_vulkan_frames.hpp"

#include <vector>

// Larger writes are queued in pieces, so that a portion can stop between two of them.
inline constexpr size_t UPLOAD_PIECE = 4u << 20;
// What a loading picture carries along: the GPU copies this in a few milliseconds.
inline constexpr size_t LOADING_UPLOAD_PORTION = 16u << 20;

struct PendingUpload {
    VkBuffer to = VK_NULL_HANDLE;
    VkDeviceSize at = 0;
    std::vector<uint8_t> bytes;
    // Set instead of `bytes`: the card copies the first `kept` bytes of a buffer that `to` replaces.
    GpuBuffer from;
    VkDeviceSize kept = 0;
};

// Graphics memory for vk_upload(); not mapped.
bool vk_make_card_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage, GpuBuffer *out);
// One like that with room for `bytes`: `b` as it is or a larger one, empty then. The card
// must be done with the old one.
bool vk_reserve_card_buffer(dai_renderer *r, GpuBuffer *b, VkDeviceSize bytes, VkBufferUsageFlags usage);
// Takes a copy of `data`. It is in the buffer before anything of the next frame
// reads it, and after the frames before that are done with the old contents.
void vk_upload(dai_renderer *r, const GpuBuffer &to, VkDeviceSize at, const void *data, size_t bytes);
// `to` takes over from `old`: its first `kept` bytes move on the card, in order with the writes
// around it, and `old` (empty afterwards) is freed once no frame can read it. Nobody waits.
void vk_replace_card_buffer(dai_renderer *r, GpuBuffer *old, const GpuBuffer &to, VkDeviceSize kept);
bool vk_make_filled_buffer(dai_renderer *r, const void *data, size_t bytes, VkBufferUsageFlags usage, GpuBuffer *out);

// By vk_frame_begin(): the oldest writes up to `limit` bytes, the rest stays pending in order.
void vk_uploads_record(dai_renderer *r, size_t limit);
void vk_uploads_forget(dai_renderer *r, VkBuffer buffer);   // by vk_free_buffer()

#endif
