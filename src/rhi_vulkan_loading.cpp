// The picture shown while pipelines build. Only clears: it needs no pipeline itself and
// touches nothing the workers or the scene use.

#include "rhi_vulkan_upload.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_frames.hpp"
#include "rhi_vulkan_fullscreen.hpp"

#include <algorithm>
#include <cmath>

namespace {

const int DOTS = 5;

void fill(dai_renderer *r, float x, float y, float w, float h, float grey) {
    VkClearAttachment what{ VK_IMAGE_ASPECT_COLOR_BIT, 0, {} };
    what.clearValue.color = { { grey, grey, grey, 1.0f } };
    const VkClearRect where{ { { (int32_t)x, (int32_t)y }, { (uint32_t)std::max(1.0f, w), (uint32_t)std::max(1.0f, h) } }, 0, 1 };
    vkCmdClearAttachments(r->cmd, 1, &what, 1, &where);
}

// A bar for how far it is, and dots that wave so that it is seen to be alive.
void draw(dai_renderer *r, float share, float seconds) {
    const float w = (float)r->shown.width, h = (float)r->shown.height, unit = h / 100.0f;
    const float bar = w * 0.3f, left = (w - bar) * 0.5f, top = h * 0.55f;
    fill(r, left, top, bar, unit * 0.6f, 0.05f);
    fill(r, left, top, bar * std::clamp(share, 0.0f, 1.0f), unit * 0.6f, 0.6f);
    for (int i = 0; i < DOTS; ++i) {
        const float lift = std::max(0.0f, std::sin(seconds * 6.0f - (float)i * 0.7f));
        fill(r, w * 0.5f + ((float)i - DOTS / 2.0f) * unit * 3.0f, h * 0.48f - lift * unit * 2.0f,
             unit * 1.4f, unit * 1.4f, 0.1f + 0.5f * lift);
    }
}

} // namespace

extern "C" dai_result dai_render_loading_picture(dai_renderer *r, float share, float seconds) {
    if (!r) return DAI_ERR_INVALID_ARG;
    vk_frame_next(r);
    vk_frame_begin(r, LOADING_UPLOAD_PORTION);
    vk_color_to_target(r, r->color_rt.image);
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = r->color_rt.view; color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = { { 0.0f, 0.0f, 0.0f, 1.0f } };
    VkRenderingInfo info{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    info.renderArea = { { 0, 0 }, r->shown };
    info.layerCount = 1; info.colorAttachmentCount = 1; info.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &info);
    draw(r, share, seconds);
    vkCmdEndRendering(r->cmd);
    vk_barrier(r->cmd, r->color_rt.image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    r->post_used = false;       // this is the picture to present
    if (!vk_frame_submit(r)) return DAI_ERR_STATE;
    r->have_frame = true;       // presenting is refused until there is one, and this may be the first
    return DAI_OK;
}
