// Finished pictures on their way out of graphics memory, in the order they went in.
// Each has a buffer the CPU caches: reading a picture out of uncached memory takes
// longer than drawing it.

#include "rhi_vulkan_readback.hpp"

#include "dai_png.hpp"

#include <vector>

namespace {

struct Outgoing {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    GpuBuffer pixels;
    size_t bytes = 0;       // of the picture in it; the buffer may be larger
};

} // namespace

struct dai_readbacks {
    Outgoing ring[DAI_READBACKS];
    uint32_t oldest = 0, waiting = 0;
};

namespace {

bool create(dai_renderer *r, Outgoing *o) {
    if (o->fence) return true;
    VkCommandBufferAllocateInfo ai{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    ai.commandPool = r->pool; ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; ai.commandBufferCount = 1;
    const VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    return vkAllocateCommandBuffers(r->dev, &ai, &o->cmd) == VK_SUCCESS &&
           vkCreateFence(r->dev, &fi, nullptr, &o->fence) == VK_SUCCESS;
}

bool make_room(dai_renderer *r, Outgoing *o, size_t bytes) {
    if (o->pixels.buf && o->pixels.size >= bytes) return true;
    vk_free_buffer(r, &o->pixels);
    return vk_make_mapped_buffer(r, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &o->pixels);
}

void record_copy(dai_renderer *r, const Outgoing &o) {
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { r->shown.width, r->shown.height, 1 };
    vkCmdCopyImageToBuffer(o.cmd, vk_present_image(r), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, o.pixels.buf, 1, &region);
    VkMemoryBarrier2 b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(o.cmd, &d);
}

// The frame has left its picture ready to be copied (record_finish), and the next one
// waits for whatever still reads it (vk_frame_begin).
bool send(dai_renderer *r, const Outgoing &o) {
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(o.cmd, 0);
    vkBeginCommandBuffer(o.cmd, &bi);
    record_copy(r, o);
    if (!vk_accepted(r, vkEndCommandBuffer(o.cmd))) return false;
    vkResetFences(r->dev, 1, &o.fence);
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1; si.pCommandBuffers = &o.cmd;
    return vk_accepted(r, vkQueueSubmit(r->queue, 1, &si, o.fence));
}

} // namespace

void vk_readbacks_destroy(dai_renderer *r) {
    if (!r->readbacks) return;
    for (Outgoing &o : r->readbacks->ring) {
        vk_free_buffer(r, &o.pixels);
        if (o.fence) vkDestroyFence(r->dev, o.fence, nullptr);
    }
    delete r->readbacks;
    r->readbacks = nullptr;
}

extern "C" {

uint32_t dai_render_readback_waiting(const dai_renderer *r) { return r && r->readbacks ? r->readbacks->waiting : 0; }

dai_result dai_render_readback_begin(dai_renderer *r) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (!r->have_frame || dai_render_readback_waiting(r) == DAI_READBACKS) return DAI_ERR_STATE;
    if (!r->readbacks) r->readbacks = new dai_readbacks();
    dai_readbacks &all = *r->readbacks;
    Outgoing &o = all.ring[(all.oldest + all.waiting) % DAI_READBACKS];
    o.bytes = (size_t)r->shown.width * r->shown.height * 4;
    if (!create(r, &o) || !make_room(r, &o, o.bytes)) return DAI_ERR_OUT_OF_MEMORY;
    if (!send(r, o)) return DAI_ERR_STATE;
    ++all.waiting;
    return DAI_OK;
}

dai_result dai_render_readback_end(dai_renderer *r, uint8_t *rgba, size_t size) {
    if (!r || !rgba) return DAI_ERR_INVALID_ARG;
    if (!dai_render_readback_waiting(r)) return DAI_ERR_STATE;
    dai_readbacks &all = *r->readbacks;
    const Outgoing &o = all.ring[all.oldest];
    if (size < o.bytes) return DAI_ERR_INVALID_ARG;
    all.oldest = (all.oldest + 1) % DAI_READBACKS;
    --all.waiting;
    if (!vk_accepted(r, vkWaitForFences(r->dev, 1, &o.fence, VK_TRUE, UINT64_MAX))) return DAI_ERR_STATE;
    vk_read_buffer(o.pixels, rgba, o.bytes);
    return DAI_OK;
}

dai_result dai_render_readback(dai_renderer *r, uint8_t *rgba, size_t size) {
    if (!r || !rgba || size < (size_t)r->shown.width * r->shown.height * 4) return DAI_ERR_INVALID_ARG;
    if (dai_render_readback_waiting(r)) return DAI_ERR_STATE;       // this one would come out behind them
    vk_frames_wait(r);      // its GPU time is known from here on
    const dai_result begun = dai_render_readback_begin(r);
    return begun == DAI_OK ? dai_render_readback_end(r, rgba, size) : begun;
}

dai_result dai_render_write_ppm(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->shown.width * r->shown.height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_ppm_rgb(path, px.data(), r->shown.width, r->shown.height) ? DAI_OK : DAI_ERR_FILE;
}

dai_result dai_render_write_png(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->shown.width * r->shown.height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_png_rgb(path, px.data(), r->shown.width, r->shown.height) ? DAI_OK : DAI_ERR_FILE;
}

} // extern "C"
