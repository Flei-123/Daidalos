// Everything whose size is that of the picture or of the scene in it: created once, rebuilt on resize.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_glass.hpp"
#include "rhi_vulkan_water.hpp"

namespace {

struct TargetSpec {
    VkExtent2D size;
    VkFormat format;
    VkSampleCountFlagBits samples;
    VkImageUsageFlags usage;
    VkImageAspectFlags aspect;
};

bool make_target(dai_renderer *r, const TargetSpec &s, Image *out) {
    return make_image(r, s.size.width, s.size.height, s.format, s.samples, s.usage, s.aspect,
                      &out->image, &out->mem, &out->view);
}

bool create_all(dai_renderer *r, VkExtent2D shown, VkExtent2D scene, VkSampleCountFlagBits samples) {
    vkDeviceWaitIdle(r->dev);
    // The post chain's images are the frame's size too, and its descriptor sets
    // point at color_rt's view. Leave them and the first post-fx frame after a
    // resize samples freed memory.
    vk_post_free_targets(r);
    vk_effects_free_targets(r);   // likewise, rebuilt on demand
    vk_glass_free_targets(r);     // likewise
    vk_reflection_destroy(r);     // half the frame's size, rebuilt on demand
    vk_targets_destroy(r);
    r->shown = shown;
    r->width = scene.width;
    r->height = scene.height;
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
    const VkExtent2D scene{ r->width, r->height };
    // TRANSFER_SRC: a reflection probe keeps a copy of what was drawn
    if (!make_target(r, { scene, r->hdr_format, one, attach | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                          color }, &r->hdr)) return false;
    // SAMPLED as well as TRANSFER_SRC: the post chain (rhi_vulkan_post.cpp)
    // binds color_rt as a texture in set_color. Creating it without SAMPLED
    // makes that descriptor invalid - llvmpipe shrugged, Intel returned an
    // undefined (flat grey) image, which is what the first postfx build
    // showed on screen with only the vignette and scanlines visible on top.
    if (!make_target(r, { r->shown, DAI_DISPLAY_FORMAT, one,
                          attach | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, color },
                     &r->color_rt)) return false;
    if (msaa && !make_target(r, { scene, r->hdr_format, r->samples, attach, color }, &r->hdr_ms)) return false;
    if (msaa && !make_target(r, { r->shown, DAI_DISPLAY_FORMAT, r->samples, attach, color }, &r->color_ms)) return false;
    // Without multisampling the effects read this very image (rhi_vulkan_effects.cpp) and glass copies it;
    // with it they get a resolved copy.
    const VkImageUsageFlags depth_usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                                        | (msaa ? 0 : VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    return make_target(r, { scene, VK_FORMAT_D32_SFLOAT, r->samples, depth_usage, VK_IMAGE_ASPECT_DEPTH_BIT }, &r->depth);
}

void vk_targets_destroy(dai_renderer *r) {
    r->kept_view = VK_NULL_HANDLE;
    for (Image *i : { &r->hdr, &r->hdr_ms, &r->color_rt, &r->color_ms, &r->depth, &r->kept }) {
        if (i->view) vkDestroyImageView(r->dev, i->view, nullptr);
        if (i->image) vkDestroyImage(r->dev, i->image, nullptr);
        if (i->mem) vkFreeMemory(r->dev, i->mem, nullptr);
        *i = Image{};
    }
}

// Dynamic rendering makes this cheap: there is no render pass and no framebuffer
// to rebuild, only images.
dai_result vk_targets_rebuild(dai_renderer *r, VkExtent2D shown, VkExtent2D scene, VkSampleCountFlagBits samples) {
    const VkExtent2D old_shown = r->shown, old_scene{ r->width, r->height };
    const VkSampleCountFlagBits old_samples = r->samples;
    if (create_all(r, shown, scene, samples)) return DAI_OK;
    // Out of memory at the new size is survivable; a renderer with no
    // targets at all is not. Go back to what was working.
    return create_all(r, old_shown, old_scene, old_samples) ? DAI_ERR_OUT_OF_MEMORY : DAI_ERR_STATE;
}

extern "C" {

dai_result dai_render_resize(dai_renderer *r, uint32_t width, uint32_t height) {
    if (!r || !width || !height) return DAI_ERR_INVALID_ARG;
    if (r->shown.width == width && r->shown.height == height) return DAI_OK;

    // Why this has to exist: the finished frame gets blitted onto the window,
    // stretched from the render resolution to the window size. Leave the render
    // resolution fixed and a maximised window shows a picture that is both the
    // wrong shape - a 16:9 frame smeared across a 21:9 monitor - and soft,
    // because 17 pixel text scaled up 2.4x is a smear of white. Following the
    // window is what makes it sharp and correctly proportioned.
    return vk_targets_rebuild(r, { width, height }, { width, height }, r->samples);
}

} // extern "C"
