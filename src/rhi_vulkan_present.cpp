// The swapchain of a window and the copy of the finished frame into it.

#include "rhi_vulkan_present.hpp"

#include <algorithm>

namespace {

// The frame is display ready bytes, so a format that converts would be wrong.
VkSurfaceFormatKHR pick_format(const Presenter &p) {
    uint32_t n = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(p.r->phys, p.vk_surface, &n, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(n);
    vkGetPhysicalDeviceSurfaceFormatsKHR(p.r->phys, p.vk_surface, &n, formats.data());
    for (const VkSurfaceFormatKHR &f : formats)
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) return f;
    return formats.empty() ? VkSurfaceFormatKHR{ VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR }
                           : formats[0];
}

void destroy_semaphores(Presenter *p) {
    for (VkSemaphore s : p->blitted) vkDestroySemaphore(p->r->dev, s, nullptr);
    p->blitted.clear();
}

// A swapchain that was handed to a new one as `oldSwapchain` is retired even if
// that call failed, and must not be passed or acquired from again. The present
// semaphores go after it: waiting for the device does not cover the display.
void drop_swapchain(Presenter *p) {
    if (p->swapchain) vkDestroySwapchainKHR(p->r->dev, p->swapchain, nullptr);
    p->swapchain = VK_NULL_HANDLE;
    p->images.clear();
    destroy_semaphores(p);
}

bool take_images(Presenter *p) {
    uint32_t n = 0;
    vkGetSwapchainImagesKHR(p->r->dev, p->swapchain, &n, nullptr);
    p->images.resize(n);
    vkGetSwapchainImagesKHR(p->r->dev, p->swapchain, &n, p->images.data());
    const VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t i = 0; i < n; ++i) {
        VkSemaphore s = VK_NULL_HANDLE;
        if (vkCreateSemaphore(p->r->dev, &si, nullptr, &s) != VK_SUCCESS) return false;
        p->blitted.push_back(s);
    }
    return true;
}

bool create_blits(Presenter *p) {
    dai_renderer *r = p->r;
    VkCommandBufferAllocateInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbi.commandPool = r->pool; cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbi.commandBufferCount = 1;
    const VkSemaphoreCreateInfo si{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    const VkFenceCreateInfo fi{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    for (Presenter::Blit &b : p->blits)
        if (vkAllocateCommandBuffers(r->dev, &cbi, &b.cmd) != VK_SUCCESS ||
            vkCreateSemaphore(r->dev, &si, nullptr, &b.acquired) != VK_SUCCESS ||
            vkCreateFence(r->dev, &fi, nullptr, &b.fence) != VK_SUCCESS) return false;
    return true;
}

// Clamped into the frame that exists: a copy that reads past it loses the
// device instead of returning an error.
void source_rect(const Presenter &p, VkOffset3D out[2]) {
    const int w = (int)p.r->shown.width, h = (int)p.r->shown.height;
    const int x0 = std::max(p.src_x, 0), y0 = std::max(p.src_y, 0);
    const int x1 = std::min(x0 + p.src_w, w), y1 = std::min(y0 + p.src_h, h);
    const bool whole = p.src_w <= 0 || p.src_h <= 0 || x1 <= x0 || y1 <= y0;
    out[0] = whole ? VkOffset3D{ 0, 0, 0 } : VkOffset3D{ x0, y0, 0 };
    out[1] = whole ? VkOffset3D{ w, h, 1 } : VkOffset3D{ x1, y1, 1 };
}

void record_blit(const Presenter &p, VkCommandBuffer cb, VkImage target) {
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkResetCommandBuffer(cb, 0);
    vkBeginCommandBuffer(cb, &bi);
    // from the stage the acquire semaphore is waited for in, or the layout could
    // change while the display still reads the image
    vk_barrier(cb, target, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, 0,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    VkImageBlit blit{};
    blit.srcSubresource = blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    source_rect(p, blit.srcOffsets);
    blit.dstOffsets[1] = { (int32_t)p.extent.width, (int32_t)p.extent.height, 1 };
    vkCmdBlitImage(cb, vk_present_image(p.r), VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit, VK_FILTER_LINEAR);
    vk_barrier(cb, target, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
               VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT, 0);
    vk_trace_mark(p.r, cb, "copy to the window");
    vkEndCommandBuffer(cb);
}

// A swapchain that is merely suboptimal still gave an image, and its semaphore
// is taken: only one that is out of date may be asked again.
Swapchain acquire(Presenter *p, VkSemaphore acquired, uint32_t *index, bool *stale) {
    if (!p->swapchain) {                // opened or rebuilt while minimised
        const Swapchain made = vk_presenter_rebuild(p);
        if (made != Swapchain::READY) return made;
    }
    const auto next = [&] {
        return vkAcquireNextImageKHR(p->r->dev, p->swapchain, UINT64_MAX, acquired, VK_NULL_HANDLE, index);
    };
    VkResult res = next();
    if (res == VK_ERROR_OUT_OF_DATE_KHR) {
        const Swapchain made = vk_presenter_rebuild(p);
        if (made != Swapchain::READY) return made;
        res = next();
    }
    *stale = res == VK_SUBOPTIMAL_KHR;
    return res == VK_SUCCESS || *stale ? Swapchain::READY : Swapchain::FAILED;
}

bool submit_blit(const Presenter &p, const Presenter::Blit &b, VkSemaphore done) {
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.waitSemaphoreCount = 1; si.pWaitSemaphores = &b.acquired; si.pWaitDstStageMask = &stage;
    si.commandBufferCount = 1; si.pCommandBuffers = &b.cmd;
    si.signalSemaphoreCount = 1; si.pSignalSemaphores = &done;
    vkResetFences(p.r->dev, 1, &b.fence);
    return vk_accepted(p.r, vkQueueSubmit(p.r->queue, 1, &si, b.fence));
}

VkResult show(const Presenter &p, uint32_t index) {
    VkPresentInfoKHR pi{ VK_STRUCTURE_TYPE_PRESENT_INFO_KHR };
    pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &p.blitted[index];
    pi.swapchainCount = 1; pi.pSwapchains = &p.swapchain; pi.pImageIndices = &index;
    return vkQueuePresentKHR(p.r->queue, &pi);
}

} // namespace

const char *vk_presenter_open(Presenter *p) {
    VkBool32 supported = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(p->r->phys, p->r->qfam, p->vk_surface, &supported);
    if (!supported) return "graphics queue cannot present to this surface";
    if (vk_presenter_rebuild(p) == Swapchain::FAILED) return "swapchain creation failed";
    return create_blits(p) ? nullptr : "no memory for presenting";
}

Swapchain vk_presenter_rebuild(Presenter *p) {
    dai_renderer *r = p->r;
    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(r->phys, p->vk_surface, &caps);
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == 0xFFFFFFFFu) extent = { p->width, p->height };      // the window decides (Wayland)
    if (!extent.width || !extent.height) return Swapchain::MINIMISED;

    const VkSurfaceFormatKHR format = pick_format(*p);
    VkSwapchainCreateInfoKHR sci{ VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    sci.surface = p->vk_surface;
    sci.minImageCount = caps.maxImageCount ? std::min(caps.minImageCount + 1, caps.maxImageCount) : caps.minImageCount + 1;
    sci.imageFormat = format.format; sci.imageColorSpace = format.colorSpace;
    sci.imageExtent = extent; sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;     // always supported, no tearing
    sci.clipped = VK_TRUE;
    sci.oldSwapchain = p->swapchain;
    vkDeviceWaitIdle(r->dev);
    VkSwapchainKHR made = VK_NULL_HANDLE;
    const VkResult created = vkCreateSwapchainKHR(r->dev, &sci, nullptr, &made);
    drop_swapchain(p);
    if (created != VK_SUCCESS) return Swapchain::FAILED;
    p->swapchain = made;
    p->extent = extent;
    p->width = extent.width; p->height = extent.height;
    if (take_images(p)) return Swapchain::READY;
    drop_swapchain(p);
    return Swapchain::FAILED;
}

dai_result vk_present(Presenter *p) {
    if (!p->r->have_frame) return DAI_ERR_STATE;
    Presenter::Blit &b = p->blits[p->blit];     // free: the last call waited for it
    uint32_t index = 0;
    bool stale = false;
    const Swapchain got = acquire(p, b.acquired, &index, &stale);
    if (got != Swapchain::READY) return got == Swapchain::MINIMISED ? DAI_OK : DAI_ERR_STATE;
    record_blit(*p, b.cmd, p->images[index]);
    if (!submit_blit(*p, b, p->blitted[index])) return DAI_ERR_STATE;
    b.pending = true;
    const VkResult shown = show(*p, index);

    // Waiting here and not in the next frame keeps that frame's input fresh.
    p->blit = (p->blit + 1) % FRAMES_IN_FLIGHT;
    Presenter::Blit &before = p->blits[p->blit];
    if (before.pending) vkWaitForFences(p->r->dev, 1, &before.fence, VK_TRUE, UINT64_MAX);
    before.pending = false;
    if (stale || shown == VK_ERROR_OUT_OF_DATE_KHR || shown == VK_SUBOPTIMAL_KHR) {
        vk_presenter_rebuild(p);
        return DAI_OK;
    }
    return shown == VK_SUCCESS ? DAI_OK : DAI_ERR_STATE;
}

void vk_presenter_close(Presenter *p) {
    dai_renderer *r = p->r;
    if (!r || !r->dev) return;
    vkDeviceWaitIdle(r->dev);
    for (Presenter::Blit &b : p->blits) {
        if (b.fence) vkDestroyFence(r->dev, b.fence, nullptr);
        if (b.acquired) vkDestroySemaphore(r->dev, b.acquired, nullptr);
        if (b.cmd) vkFreeCommandBuffers(r->dev, r->pool, 1, &b.cmd);
    }
    drop_swapchain(p);
    if (p->vk_surface) vkDestroySurfaceKHR(r->instance, p->vk_surface, nullptr);
}
