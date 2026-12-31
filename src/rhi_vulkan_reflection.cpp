// The mirrored pass for water at high quality: the scene again, seen from
// under the surface. Its depth tells shaders/include/water_mirror.glsl how far off
// a mirrored thing is, so waves can bend the ray and not just the picture.

#include "rhi_vulkan_water.hpp"
#include "rhi_vulkan_sea.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_gather.hpp"

#include <algorithm>

namespace {

// Waves also mirror what lies beyond the edge of the view: a little beside it, for
// their crests lie across, and a lot below, where the rays go up.
const float WIDER = 1.15f, TILT = 0.25f;        // tangent of how far waves turn a ray
const float ABOVE_HORIZON = 0.05f;              // of half the picture, spared for a wave in the distance

float sign_of(float v) { return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f); }

// Replaces the near plane by the water surface (Lengyel's oblique frustum, for
// reversed depth), so nothing below the water shows up in the mirror.
void clip_below(Mat4 *proj, const Mat4 &view, float level) {
    Mat4 inv_view, inv_proj;
    if (!mat_invert(view, &inv_view) || !mat_invert(*proj, &inv_proj)) return;
    const float world[4] = { 0.0f, 1.0f, 0.0f, -level };
    float c[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k) c[i] += inv_view.m[i * 4 + k] * world[k];
    // the far corner of the view that lies farthest above the water; clip space y points down
    const float corner[4] = { sign_of(c[0] * proj->m[0]), sign_of(c[1] * proj->m[5]), DAI_DEPTH_CLEAR, 1.0f };
    float q[4] = { 0, 0, 0, 0 };
    for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 4; ++k) q[i] += inv_proj.m[k * 4 + i] * corner[k];
    float d = c[0] * q[0] + c[1] * q[1] + c[2] * q[2] + c[3] * q[3];
    if (fabsf(d) < 1e-6f) return;
    // z = w - (above water) / d: the water is the near plane, the corner stays on the far one
    for (int i = 0; i < 4; ++i) proj->m[i * 4 + 2] = proj->m[i * 4 + 3] - c[i] / d;
}

// Up part of the direction seen at x, y of the picture (-1..1, y down).
float climb_at(const Mat4 &proj, const Mat4 &view, float x, float y) {
    const float right = (x + proj.m[8]) / proj.m[0], up = (y + proj.m[9]) / proj.m[5];
    return view.m[4] * right + view.m[5] * up - view.m[6];
}

// Where the horizon is highest in the picture, -1 when it is not in it.
float horizon(const Mat4 &proj, const Mat4 &view) {
    float highest = 1.0f;
    for (float x : { -1.0f, 1.0f }) {
        const float top = climb_at(proj, view, x, -1.0f), bottom = climb_at(proj, view, x, 1.0f);
        if (top <= 0.0f || top - bottom < 1e-6f) return -1.0f;
        highest = fminf(highest, 2.0f * top / (top - bottom) - 1.0f);
    }
    return highest;
}

// Water is only seen below the horizon, so the mirrored picture need not hold more.
// Mirroring flips the winding; flipping clip space y flips it back, so every
// pipeline works unchanged.
void frame_water(Mat4 *proj, const Mat4 &view) {
    const float beyond = TILT * fabsf(proj->m[5]);
    const float top = fmaxf(horizon(*proj, view) - ABOVE_HORIZON, -1.0f - beyond), bottom = 1.0f + beyond;
    const float middle = 0.5f * (top + bottom), half = 0.5f * (bottom - top);
    for (int i = 0; i < 4; ++i) {
        proj->m[i * 4 + 1] = (middle * proj->m[i * 4 + 3] - proj->m[i * 4 + 1]) / half;
        proj->m[i * 4] /= WIDER;
    }
}

} // namespace

struct dai_reflection {
    Image color, color_ms, depth, depth_ms;
    uint32_t width = 0, height = 0;
    Reflection camera;      // that looked at what is in them
    bool lasts = false;     // good for the next frame, too
};

namespace {

// Waves of a sea break the mirrored picture up far more than the ripples of a lake,
// so a coarser one costs less and looks the same.
const float SEA_MIRROR_SCALE = 0.35f, FINE_SEA_MIRROR_SCALE = 0.5f;
const float LAKE_MIRROR_SCALE = 0.5f, ENOUGH_LINES = 1080.0f;       // more of them are lost in the ripples

const uint32_t MANY_FRAMES = 8;     // of a gathered picture: every second shows what the one before it mirrors

float scale_of(const dai_renderer *r) {
    const bool fine = r->quality >= DAI_QUALITY_ULTRA;
    if (vk_sea_active(r)) return fine ? FINE_SEA_MIRROR_SCALE : SEA_MIRROR_SCALE;
    return fine ? std::min(std::max(ENOUGH_LINES / (float)r->height, LAKE_MIRROR_SCALE), 1.0f) : LAKE_MIRROR_SCALE;
}

bool is_second(const dai_renderer *r) { return r->gather.index % 2 == 1; }

bool make_target(dai_renderer *r, Image *out, VkFormat format, VkSampleCountFlagBits samples, VkImageUsageFlags usage) {
    const bool depth = format == VK_FORMAT_D32_SFLOAT;
    usage |= depth ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    return make_image(r, r->reflection->width, r->reflection->height, format, samples, usage,
                      depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, &out->image, &out->mem, &out->view);
}

bool make_targets(dai_renderer *r, uint32_t w, uint32_t h) {
    dai_reflection *f = new dai_reflection();
    r->reflection = f;
    f->width = w; f->height = h;
    const VkImageUsageFlags read = VK_IMAGE_USAGE_SAMPLED_BIT;
    bool ok = make_target(r, &f->color, r->hdr_format, VK_SAMPLE_COUNT_1_BIT, read) &&
              make_target(r, &f->depth, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, read);
    if (ok && r->samples != VK_SAMPLE_COUNT_1_BIT)
        ok = make_target(r, &f->color_ms, r->hdr_format, r->samples, 0) &&
             make_target(r, &f->depth_ms, VK_FORMAT_D32_SFLOAT, r->samples, 0);
    if (!ok) vk_reflection_destroy(r);
    return ok;
}

// False when there are none. The size changes with the quality, too.
bool have_targets(dai_renderer *r) {
    const float scale = scale_of(r);
    const uint32_t w = (uint32_t)ceilf(r->width * scale), h = (uint32_t)ceilf(r->height * scale);
    if (r->reflection && r->reflection->width == w && r->reflection->height == h) return true;
    if (r->reflection) vkDeviceWaitIdle(r->dev);
    vk_reflection_destroy(r);
    return make_targets(r, w, h);
}

void open_targets(dai_renderer *r, const dai_reflection *f) {
    for (VkImage img : { f->color.image, f->color_ms.image })
        if (img)
            vk_barrier(r->cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                       VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, 0,
                       VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
    // the resolve of a depth buffer is done by the colour output stage
    for (VkImage img : { f->depth.image, f->depth_ms.image })
        if (img)
            vk_barrier(r->cmd, img, VK_IMAGE_ASPECT_DEPTH_BIT,
                       VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                       VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, 0,
                       VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                       VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
}

// `ms` is what is drawn into with multisampling, `image` what comes out.
VkRenderingAttachmentInfo attachment(const Image &image, const Image &ms, VkImageLayout layout,
                                     VkResolveModeFlagBits resolve) {
    VkRenderingAttachmentInfo a{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    a.imageView = ms.view ? ms.view : image.view;
    a.imageLayout = layout;
    a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    a.storeOp = ms.view ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (!ms.view) return a;
    a.resolveMode = resolve;
    a.resolveImageView = image.view;
    a.resolveImageLayout = layout;
    return a;
}

void close_target(dai_renderer *r, const Image &image, bool depth) {
    vk_barrier(r->cmd, image.image, depth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT,
               depth ? VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT,
               VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

void set_viewport(dai_renderer *r, const dai_reflection *f) {
    float pane[4];
    vk_reflection_pane(r, pane);
    VkViewport vp{ pane[0] * f->width, pane[1] * f->height, pane[2] * f->width, pane[3] * f->height, 0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, { f->width, f->height } };
    vkCmdSetViewport(r->cmd, 0, 1, &vp);
    vkCmdSetScissor(r->cmd, 0, 1, &sc);
}

} // namespace

bool vk_reflection_camera(const dai_renderer *r, float aspect, Reflection *out) {
    float level = r->water_desc.level;
    if (r->side_view || !r->water_on || r->quality < DAI_QUALITY_HIGH || r->ortho_size > 0.0f ||
        r->eye[1] <= level || vk_sea_mirror_share(r) <= 0.0f) return false;
    Mat4 mirror = mat_identity();
    mirror.m[5] = -1.0f;
    mirror.m[13] = 2.0f * level;
    const Viewpoint camera = vk_viewpoint(r, aspect);
    out->view = mat_mul(camera.view, mirror);
    Mat4 proj = camera.proj;
    frame_water(&proj, camera.view);
    out->ray_viewproj = mat_mul(proj, out->view);
    clip_below(&proj, out->view, level);
    out->viewproj = mat_mul(proj, out->view);
    out->lines = scale_of(r);
    out->eye[0] = camera.eye[0]; out->eye[1] = 2.0f * level - camera.eye[1]; out->eye[2] = camera.eye[2];
    return true;
}

void vk_reflection_pane(const dai_renderer *r, float *out) {
    const float *clip = r->world_clip;
    const bool full = clip[2] <= 0.0f || clip[3] <= 0.0f;
    out[0] = full ? 0.0f : clip[0] / r->width;
    out[1] = full ? 0.0f : clip[1] / r->height;
    out[2] = full ? 1.0f : clip[2] / r->width;
    out[3] = full ? 1.0f : clip[3] / r->height;
}

bool vk_reflection_again(const dai_renderer *r, Reflection *camera) {
    if (!vk_gathers(r) || !is_second(r) || !r->reflection || !r->reflection->lasts) return false;
    *camera = r->reflection->camera;
    return true;
}

bool vk_reflection_begin(dai_renderer *r, const Reflection &camera) {
    if (!have_targets(r)) return false;
    dai_reflection *f = r->reflection;
    f->camera = camera;
    f->lasts = vk_gathers(r) && r->gather.count >= MANY_FRAMES && !is_second(r);
    open_targets(r, f);
    const VkRenderingAttachmentInfo ca = attachment(f->color, f->color_ms, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                                                    VK_RESOLVE_MODE_AVERAGE_BIT);
    // an average of two depths is a surface that exists nowhere
    VkRenderingAttachmentInfo da = attachment(f->depth, f->depth_ms, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL,
                                              VK_RESOLVE_MODE_SAMPLE_ZERO_BIT);
    da.clearValue.depthStencil = { DAI_DEPTH_CLEAR, 0 };
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { f->width, f->height } };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &ca;
    ri.pDepthAttachment = &da;
    vkCmdBeginRendering(r->cmd, &ri);
    set_viewport(r, f);
    return true;
}

void vk_reflection_end(dai_renderer *r) {
    vkCmdEndRendering(r->cmd);
    close_target(r, r->reflection->color, false);
    close_target(r, r->reflection->depth, true);
}

VkImageView vk_reflection_view(const dai_renderer *r) {
    return r->reflection ? r->reflection->color.view : VK_NULL_HANDLE;
}

VkImageView vk_reflection_depth(const dai_renderer *r) {
    return r->reflection ? r->reflection->depth.view : VK_NULL_HANDLE;
}

void vk_reflection_destroy(dai_renderer *r) {
    dai_reflection *f = r->reflection;
    if (!f) return;
    for (Image *i : { &f->color, &f->color_ms, &f->depth, &f->depth_ms }) {
        if (i->view) vkDestroyImageView(r->dev, i->view, nullptr);
        if (i->image) vkDestroyImage(r->dev, i->image, nullptr);
        if (i->mem) vkFreeMemory(r->dev, i->mem, nullptr);
    }
    delete f;
    r->reflection = nullptr;
}
