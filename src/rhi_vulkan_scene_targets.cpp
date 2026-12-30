// The pass the scene is drawn in: which images it draws into and what is kept of them.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_glass.hpp"

namespace {

bool multisampled(const dai_renderer *r) { return r->samples != VK_SAMPLE_COUNT_1_BIT; }

void attach_target(dai_renderer *r, const Image &image, VkImageAspectFlags aspect) {
    if (!image.image) return;
    const bool depth = aspect == VK_IMAGE_ASPECT_DEPTH_BIT;
    // the resolve of a depth buffer is done by the colour output stage
    vk_barrier(r->cmd, image.image, aspect, VK_IMAGE_LAYOUT_UNDEFINED,
               depth ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, 0,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
               depth ? VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT
                     : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
}

// `ms` is what is drawn into with multisampling, `image` what comes out.
VkRenderingAttachmentInfo color_attachment(const Image &image, const Image &ms, bool goes_on) {
    VkRenderingAttachmentInfo ca{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    const bool msaa = ms.view != VK_NULL_HANDLE;
    ca.imageView = msaa ? ms.view : image.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ca.storeOp = msaa && !goes_on ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (msaa) {
        ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        ca.resolveImageView = image.view;
        ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    return ca;
}

VkRenderingAttachmentInfo depth_attachment(const dai_renderer *r, bool goes_on) {
    // Depth survives the pass only when the line overlay will test against it
    // or something reads it; storing multisampled depth is real bandwidth on
    // integrated graphics.
    const bool read = goes_on || vk_effects_need_depth(r), msaa = multisampled(r);
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = r->depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = r->lines_count || goes_on || (read && !msaa) ? VK_ATTACHMENT_STORE_OP_STORE
                                                              : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.clearValue.depthStencil = { DAI_DEPTH_CLEAR, 0 };
    if (read && msaa) {
        // an average of two depths is a surface that exists nowhere
        da.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        da.resolveImageView = vk_glass_solid_depth(r).view;
        da.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    }
    return da;
}

void begin(dai_renderer *r, const VkRenderingAttachmentInfo &color, const VkRenderingAttachmentInfo &depth, const VkRect2D &area) {
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = area;
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    ri.pDepthAttachment = &depth;
    vkCmdBeginRendering(r->cmd, &ri);
}

} // namespace

void vk_scene_targets_open(dai_renderer *r, bool goes_on) {
    for (const Image *img : { &r->hdr, &r->hdr_ms }) attach_target(r, *img, VK_IMAGE_ASPECT_COLOR_BIT);
    attach_target(r, r->depth, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (multisampled(r) && (goes_on || vk_effects_need_depth(r))) attach_target(r, vk_glass_solid_depth(r), VK_IMAGE_ASPECT_DEPTH_BIT);

    VkRenderingAttachmentInfo color = color_attachment(r->hdr, r->hdr_ms, goes_on);
    float clear[3];
    vk_display_to_scene(r, r->clear, clear);
    color.clearValue.color = { { clear[0], clear[1], clear[2], 1.0f } };
    // the view on a screen is a corner of the targets, the rest is not worth clearing
    begin(r, color, depth_attachment(r, goes_on),
          r->side_view ? VkRect2D{ { 0, 0 }, { (uint32_t)r->world_clip[2], (uint32_t)r->world_clip[3] } }
                       : VkRect2D{ { 0, 0 }, { r->width, r->height } });
}

void vk_scene_targets_reopen(dai_renderer *r, const VkRect2D &area) {
    VkRenderingAttachmentInfo color = color_attachment(r->hdr, r->hdr_ms, true);
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    VkRenderingAttachmentInfo depth{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    depth.imageView = vk_glass_own_depth(r).view;
    depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    begin(r, color, depth, area);
}
