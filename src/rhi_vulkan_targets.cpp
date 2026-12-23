// Everything whose size is the frame's size: created once, rebuilt on resize
// and read back from.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_water.hpp"

#include <vector>

namespace daiimg {
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
bool write_ppm_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
}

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

} // namespace

// HDR: the scene is drawn here, the output pass samples it.
// Display: tone mapped result plus overlays; color_rt is what gets read back.
bool vk_targets_create(dai_renderer *r) {
    const VkImageUsageFlags attach = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const VkImageAspectFlags color = VK_IMAGE_ASPECT_COLOR_BIT;
    const VkSampleCountFlagBits one = VK_SAMPLE_COUNT_1_BIT;
    const bool msaa = r->samples != one;
    if (!make_target(r, { r->hdr_format, one, attach | VK_IMAGE_USAGE_SAMPLED_BIT, color }, &r->hdr)) return false;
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
    // Without multisampling the effects read this very image (rhi_vulkan_effects.cpp);
    // with it they get a resolved copy.
    const VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                        | (msaa ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT);
    if (!make_target(r, { VK_FORMAT_D32_SFLOAT, r->samples, depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT },
                     &r->depth)) return false;
    return vk_make_buffer(r, (VkDeviceSize)r->width * r->height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &r->readback, false);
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
    //
    // Dynamic rendering makes this cheap: there is no render pass and no
    // framebuffer to rebuild, only three images and the readback buffer.
    vkDeviceWaitIdle(r->dev);

    // The post chain's images are the frame's size too, and its descriptor
    // sets point at color_rt's view - which was just destroyed. Leave them and
    // the first post-fx frame after a resize samples freed memory.
    vk_post_free_targets(r);
    vk_effects_free_targets(r);   // likewise, rebuilt on demand
    vk_reflection_destroy(r);     // half the frame's size, rebuilt on demand
    vk_targets_destroy(r);

    const uint32_t old_w = r->width, old_h = r->height;
    r->width = width;
    r->height = height;

    auto rebuild = [&]() -> bool {
        vk_targets_destroy(r);
        if (!vk_targets_create(r)) return false;
        // Rebuilt at the NEW size and re-pointed at the new color_rt view. If
        // the chain never initialised there is nothing to rebuild and the
        // resize still succeeds - post_ready stays false and post-fx stays off.
        if (r->post_ready && !vk_post_make_targets(r)) {
            r->post_ready = false;
            return false;
        }
        return true;
    };

    if (!rebuild()) {
        // Out of memory at the new size is survivable; a renderer with no
        // targets at all is not. Go back to what was working.
        r->width = old_w;
        r->height = old_h;
        if (!rebuild()) return DAI_ERR_STATE;
        return DAI_ERR_OUT_OF_MEMORY;
    }

    // There is no finished frame at the new size yet, so nothing may be read
    // back or presented until the next one is drawn.
    r->have_frame = false;
    return DAI_OK;
}

dai_result dai_render_readback(dai_renderer *r, uint8_t *rgba, size_t size) {
    if (!r || !rgba) return DAI_ERR_INVALID_ARG;
    if (!r->have_frame) return DAI_ERR_STATE;
    size_t need = (size_t)r->width * r->height * 4;
    if (size < need) return DAI_ERR_INVALID_ARG;
    void *p = nullptr;
    if (vkMapMemory(r->dev, r->readback.mem, 0, need, 0, &p) != VK_SUCCESS) return DAI_ERR_STATE;
    std::memcpy(rgba, p, need);
    vkUnmapMemory(r->dev, r->readback.mem);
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
