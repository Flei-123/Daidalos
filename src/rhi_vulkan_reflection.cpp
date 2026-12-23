// The mirrored pass for water at high quality: the scene again, seen from
// under the surface, at half resolution.

#include "rhi_vulkan_water.hpp"
#include "rhi_vulkan_frame.hpp"

namespace {

float sign_of(float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }

// Replaces the near plane by the water surface (Lengyel's oblique frustum, for
// a 0..1 depth range), so nothing below the water shows up in the mirror.
void clip_below(Mat4 *proj, const Mat4 &view, float level) {
    Mat4 inv_view, inv_proj;
    if (!mat_invert(view, &inv_view) || !mat_invert(*proj, &inv_proj)) return;
    const float world[4] = { 0.0f, 1.0f, 0.0f, -level };
    float c[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k) c[i] += inv_view.m[i * 4 + k] * world[k];
    const float corner[4] = { sign_of(c[0]), sign_of(c[1]), 1.0f, 1.0f };
    float q[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k) q[i] += inv_proj.m[k * 4 + i] * corner[k];
    float d = c[0] * q[0] + c[1] * q[1] + c[2] * q[2] + c[3] * q[3];
    if (fabsf(d) < 1e-6f) return;
    for (int i = 0; i < 4; ++i) proj->m[i * 4 + 2] = c[i] / d;
}

} // namespace

struct dai_reflection {
    Image color, color_ms, depth;
    uint32_t width = 0, height = 0;
};

namespace {

bool make_targets(dai_renderer *r) {
    uint32_t w = (r->width + 1) / 2, h = (r->height + 1) / 2;
    dai_reflection *f = new dai_reflection();
    r->reflection = f;
    f->width = w; f->height = h;
    const VkImageUsageFlags attach = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    bool ok = make_image(r, w, h, r->hdr_format, VK_SAMPLE_COUNT_1_BIT, attach | VK_IMAGE_USAGE_SAMPLED_BIT,
                         VK_IMAGE_ASPECT_COLOR_BIT, &f->color.image, &f->color.mem, &f->color.view);
    if (ok && r->samples != VK_SAMPLE_COUNT_1_BIT)
        ok = make_image(r, w, h, r->hdr_format, r->samples, attach, VK_IMAGE_ASPECT_COLOR_BIT,
                        &f->color_ms.image, &f->color_ms.mem, &f->color_ms.view);
    ok = ok && make_image(r, w, h, VK_FORMAT_D32_SFLOAT, r->samples, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
                          VK_IMAGE_ASPECT_DEPTH_BIT, &f->depth.image, &f->depth.mem, &f->depth.view);
    if (!ok) vk_reflection_destroy(r);
    return ok;
}

void set_half_viewport(dai_renderer *r, const dai_reflection *f) {
    const float *clip = r->world_clip;
    bool full = clip[2] <= 0.0f || clip[3] <= 0.0f;
    VkViewport vp{ full ? 0 : clip[0] * 0.5f, full ? 0 : clip[1] * 0.5f,
                   (full ? (float)r->width : clip[2]) * 0.5f, (full ? (float)r->height : clip[3]) * 0.5f,
                   0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, { f->width, f->height } };
    vkCmdSetViewport(r->cmd, 0, 1, &vp);
    vkCmdSetScissor(r->cmd, 0, 1, &sc);
}

} // namespace

bool vk_reflection_camera(const dai_renderer *r, float aspect, Reflection *out) {
    float level = r->water_desc.level;
    if (!r->water_on || r->quality != DAI_QUALITY_HIGH || r->ortho_size > 0.0f || r->eye[1] <= level)
        return false;
    Mat4 mirror = mat_identity();
    mirror.m[5] = -1.0f;
    mirror.m[13] = 2.0f * level;
    out->view = mat_mul(mat_look_at(r->eye, r->target, r->up), mirror);
    Mat4 proj = mat_perspective(r->fov, aspect, r->znear, r->zfar);
    // Mirroring flips the winding; flipping clip space y flips it back, so
    // every pipeline works unchanged. The water shader reads v upside down.
    for (int i = 0; i < 4; ++i) proj.m[i * 4 + 1] = -proj.m[i * 4 + 1];
    out->ray_viewproj = mat_mul(proj, out->view);
    clip_below(&proj, out->view, level);
    out->viewproj = mat_mul(proj, out->view);
    out->eye[0] = r->eye[0]; out->eye[1] = 2.0f * level - r->eye[1]; out->eye[2] = r->eye[2];
    return true;
}

bool vk_reflection_begin(dai_renderer *r) {
    if (!r->reflection && !make_targets(r)) return false;
    dai_reflection *f = r->reflection;
    bool msaa = r->samples != VK_SAMPLE_COUNT_1_BIT;
    for (VkImage img : { f->color.image, f->color_ms.image })
        if (img)
            vk_barrier(r->cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                       VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    vk_barrier(r->cmd, f->depth.image, VK_IMAGE_ASPECT_DEPTH_BIT,
               VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
               VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0,
               VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);

    VkRenderingAttachmentInfo ca{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    ca.imageView = msaa ? f->color_ms.view : f->color.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ca.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (msaa) {
        ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        ca.resolveImageView = f->color.view;
        ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = f->depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; da.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.clearValue.depthStencil = { 1.0f, 0 };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { f->width, f->height } };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(r->cmd, &ri);
    set_half_viewport(r, f);
    return true;
}

void vk_reflection_end(dai_renderer *r) {
    vkCmdEndRendering(r->cmd);
    vk_barrier(r->cmd, r->reflection->color.image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

VkImageView vk_reflection_view(const dai_renderer *r) {
    return r->reflection ? r->reflection->color.view : VK_NULL_HANDLE;
}

void vk_reflection_destroy(dai_renderer *r) {
    dai_reflection *f = r->reflection;
    if (!f) return;
    for (Image *i : { &f->color, &f->color_ms, &f->depth }) {
        if (i->view) vkDestroyImageView(r->dev, i->view, nullptr);
        if (i->image) vkDestroyImage(r->dev, i->image, nullptr);
        if (i->mem) vkFreeMemory(r->dev, i->mem, nullptr);
    }
    delete f;
    r->reflection = nullptr;
}
