// Everything whose size is the frame's size: created once, rebuilt on resize
// and read back from.

#include "dai_png.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_glass.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_water.hpp"

#include <vector>

namespace {

struct TargetSpec {
    VkFormat format;
    VkSampleCountFlagBits samples;
    VkImageUsageFlags usage;
    VkImageAspectFlags aspect;
};

bool make_target(dai_renderer *r, const TargetSpec &s, Image *out) {
    return make_image(r, r->width, r->height, s.format, s.samples, s.usage, s.aspect,
                      &out->image, &out->mem, &out->view);
}

// Copies the finished frame into memory the CPU caches: reading a picture out
// of uncached memory takes longer than drawing it.
bool fetch_picture(dai_renderer *r, size_t bytes) {
    vk_frames_wait(r);
    if (!r->readback.buf && !vk_make_mapped_buffer(r, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                   VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &r->readback)) {
        vk_free_buffer(r, &r->readback);
        return false;
    }
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { r->width, r->height, 1 };
    OutsideFrame commands(r);
    vkCmdCopyImageToBuffer(r->cmd, vk_present_image(r), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, r->readback.buf, 1, &region);
    VkMemoryBarrier2 b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    b.srcStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT; b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT; b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(r->cmd, &d);
    return true;
}

bool create_all(dai_renderer *r, uint32_t width, uint32_t height, VkSampleCountFlagBits samples) {
    vkDeviceWaitIdle(r->dev);
    // The post chain's images are the frame's size too, and its descriptor sets
    // point at color_rt's view. Leave them and the first post-fx frame after a
    // resize samples freed memory.
    vk_post_free_targets(r);
    vk_effects_free_targets(r);   // likewise, rebuilt on demand
    vk_glass_free_targets(r);     // likewise
    vk_reflection_destroy(r);     // half the frame's size, rebuilt on demand
    vk_targets_destroy(r);
    r->width = width;
    r->height = height;
    r->samples = samples;
    r->have_frame = false;        // nothing to read back or show until the next one is drawn
    if (!vk_targets_create(r)) return false;
    // If the chain never initialised there is nothing to rebuild and the resize
    // still succeeds - post_ready stays false and post-fx stays off.
    if (r->post_ready && !vk_post_make_targets(r)) {
        r->post_ready = false;
        return false;
    }
    return true;
}

} // namespace

// HDR: the scene is drawn here, the output pass samples it.
// Display: tone mapped result plus overlays; color_rt is what gets read back.
bool vk_targets_create(dai_renderer *r) {
    const VkImageUsageFlags attach = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const VkImageAspectFlags color = VK_IMAGE_ASPECT_COLOR_BIT;
    const VkSampleCountFlagBits one = VK_SAMPLE_COUNT_1_BIT;
    const bool msaa = r->samples != one;
    // TRANSFER_SRC: a reflection probe keeps a copy of what was drawn
    if (!make_target(r, { r->hdr_format, one, attach | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          color }, &r->hdr)) return false;
    // SAMPLED as well as TRANSFER_SRC: the post chain (rhi_vulkan_post.cpp)
    // binds color_rt as a texture in set_color. Creating it without SAMPLED
    // makes that descriptor invalid - llvmpipe shrugged, Intel returned an
    // undefined (flat grey) image, which is what the first postfx build
    // showed on screen with only the vignette and scanlines visible on top.
    if (!make_target(r, { DAI_DISPLAY_FORMAT, one,
                          attach | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, color },
                     &r->color_rt)) return false;
    if (msaa && !make_target(r, { r->hdr_format, r->samples, attach, color }, &r->hdr_ms)) return false;
    if (msaa && !make_target(r, { DAI_DISPLAY_FORMAT, r->samples, attach, color }, &r->color_ms)) return false;
    // Without multisampling the effects read this very image (rhi_vulkan_effects.cpp) and glass copies it;
    // with it they get a resolved copy.
    const VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                        | (msaa ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    return make_target(r, { VK_FORMAT_D32_SFLOAT, r->samples, depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT }, &r->depth);
}

void vk_targets_destroy(dai_renderer *r) {
    for (Image *i : { &r->hdr, &r->hdr_ms, &r->color_rt, &r->color_ms, &r->depth }) {
        if (i->view) vkDestroyImageView(r->dev, i->view, nullptr);
        if (i->image) vkDestroyImage(r->dev, i->image, nullptr);
        if (i->mem) vkFreeMemory(r->dev, i->mem, nullptr);
        *i = Image{};
    }
    vk_free_buffer(r, &r->readback);
}

// Dynamic rendering makes this cheap: there is no render pass and no framebuffer
// to rebuild, only images.
dai_result vk_targets_rebuild(dai_renderer *r, uint32_t width, uint32_t height, VkSampleCountFlagBits samples) {
    const uint32_t old_w = r->width, old_h = r->height;
    const VkSampleCountFlagBits old_samples = r->samples;
    if (create_all(r, width, height, samples)) return DAI_OK;
    // Out of memory at the new size is survivable; a renderer with no
    // targets at all is not. Go back to what was working.
    return create_all(r, old_w, old_h, old_samples) ? DAI_ERR_OUT_OF_MEMORY : DAI_ERR_STATE;
}

extern "C" {

dai_result dai_render_resize(dai_renderer *r, uint32_t width, uint32_t height) {
    if (!r || !width || !height) return DAI_ERR_INVALID_ARG;
    if (r->width == width && r->height == height) return DAI_OK;

    // Why this has to exist: the finished frame gets blitted onto the window,
    // stretched from the render resolution to the window size. Leave the render
    // resolution fixed and a maximised window shows a picture that is both the
    // wrong shape - a 16:9 frame smeared across a 21:9 monitor - and soft,
    // because 17 pixel text scaled up 2.4x is a smear of white. Following the
    // window is what makes it sharp and correctly proportioned.
    return vk_targets_rebuild(r, width, height, r->samples);
}

dai_result dai_render_readback(dai_renderer *r, uint8_t *rgba, size_t size) {
    if (!r || !rgba) return DAI_ERR_INVALID_ARG;
    if (!r->have_frame) return DAI_ERR_STATE;
    size_t need = (size_t)r->width * r->height * 4;
    if (size < need) return DAI_ERR_INVALID_ARG;
    if (!fetch_picture(r, need)) return DAI_ERR_OUT_OF_MEMORY;
    vk_read_buffer(r->readback, rgba, need);
    return DAI_OK;
}

dai_result dai_render_write_ppm(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->width * r->height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_ppm_rgb(path, px.data(), r->width, r->height) ? DAI_OK : DAI_ERR_FILE;
}

dai_result dai_render_write_png(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->width * r->height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_png_rgb(path, px.data(), r->width, r->height) ? DAI_OK : DAI_ERR_FILE;
}

} // extern "C"
