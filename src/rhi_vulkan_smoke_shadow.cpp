// The shadow of smoke: a picture of its optical depth as the sun sees it, in four
// steps through all of it (shaders/include/smoke_shadow.glsl). A depth map cannot
// hold what lets half of the light through.

#include "dai_particles.h"
#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_image.hpp"
#include "rhi_vulkan_particles.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>

struct dai_smoke_shadow {
    Image picture;
    VkSampler sampler = VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
};

namespace {

enum { BIND_SMOKE = 15 };       // set 0
const uint32_t SHADOW_SIZE = 512;
const VkFormat FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
const float REACH = 80.0f;      // metres from the camera; smoke further away throws no shadow

void bind(dai_renderer *r, VkImageView view) {
    const VkDescriptorImageInfo info{ r->smoke_shadow->sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = BIND_SMOKE; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = &info;
    vk_frame_sets_write(r, &w, 1);
}

struct Box { float low[3], high[3]; };

// The smoke along the axes of `view`, which looks from the sun. false = there is none.
bool smoke_box(const dai_renderer *r, const Mat4 &view, Box *box) {
    std::fill_n(box->low, 3, 1e30f);
    std::fill_n(box->high, 3, -1e30f);
    for (uint32_t i = 0; i < r->particle_count; ++i) {
        const dai_particle &p = r->particles[i];
        const float away[3] = { p.position.x - r->eye[0], p.position.y - r->eye[1], p.position.z - r->eye[2] };
        if (p.blend != DAI_BLEND_SMOKE || v_dot(away, away) > REACH * REACH) continue;
        for (int axis = 0; axis < 3; ++axis) {
            const float at = view.m[axis] * p.position.x + view.m[4 + axis] * p.position.y +
                             view.m[8 + axis] * p.position.z + view.m[12 + axis];
            box->low[axis] = std::min(box->low[axis], at - p.size * 0.5f);
            box->high[axis] = std::max(box->high[axis], at + p.size * 0.5f);
        }
    }
    return box->low[0] <= box->high[0];
}

} // namespace

bool vk_smoke_shadow_init(dai_renderer *r) {
    dai_smoke_shadow *s = r->smoke_shadow = new dai_smoke_shadow();
    s->sampler = vk_smooth_sampler(r);
    ImageSpec image;
    image.format = FORMAT;
    image.width = image.height = SHADOW_SIZE;
    image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    if (!s->sampler || !vk_image_create(r, image, &s->picture)) return false;
    {
        const OutsideFrame now(r);      // a set needs a readable image even without smoke
        vk_image_transition(r->cmd, s->picture.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    bind(r, s->picture.view);
    PipelineSpec p;
    p.vert = "smoke_shadow.vert.spv"; p.frag = "smoke_shadow.frag.spv";
    p.layout = r->layout;
    p.binds = &vk_particle_binding(); p.bind_count = 1;
    p.attrs = vk_particle_attributes().data(); p.attr_count = (uint32_t)vk_particle_attributes().size();
    p.depth_test = p.depth_write = false;
    p.depth = VK_FORMAT_UNDEFINED;
    p.color = FORMAT;
    p.blend = Blend::Sum;
    return vk_build_pipeline(r, p, &s->pipe);
}

void vk_smoke_shadow_destroy(dai_renderer *r) {
    dai_smoke_shadow *s = r->smoke_shadow;
    if (!s) return;
    if (s->pipe) vkDestroyPipeline(r->dev, s->pipe, nullptr);
    if (s->sampler) vkDestroySampler(r->dev, s->sampler, nullptr);
    vk_image_destroy(r, &s->picture);
    delete s;
    r->smoke_shadow = nullptr;
}

void vk_smoke_shadow_fit(dai_renderer *r, ShadowSetup *out) {
    out->smoke = false;
    if (!r->shadows || r->sun_intensity <= 0.0f) return;
    const float up[3] = { 0, fabsf(r->sun_dir[1]) > 0.98f ? 0.0f : 1.0f, fabsf(r->sun_dir[1]) > 0.98f ? 1.0f : 0.0f };
    const float sun[3] = { r->eye[0] + r->sun_dir[0], r->eye[1] + r->sun_dir[1], r->eye[2] + r->sun_dir[2] };
    const Mat4 view = mat_look_at(sun, r->eye, up);
    Box box;
    if (!smoke_box(r, view, &box)) return;
    out->smoke = true;      // the view looks along its negative z
    out->smoke_viewproj = mat_mul(mat_ortho(box.low[0], box.high[0], box.low[1], box.high[1], -box.high[2], -box.low[2]), view);
}

void vk_smoke_shadow_record(dai_renderer *r) {
    const dai_smoke_shadow *s = r->smoke_shadow;
    vk_color_to_target(r, s->picture.image);
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = s->picture.view; color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { SHADOW_SIZE, SHADOW_SIZE } };
    ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &ri);
    vk_set_full_viewport(r->cmd, SHADOW_SIZE, SHADOW_SIZE);
    vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->pipe);
    const uint32_t first_view = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &first_view);
    const VkDeviceSize start = 0;
    vkCmdBindVertexBuffers(r->cmd, 0, 1, &r->frame->particles.buf, &start);
    vkCmdDraw(r->cmd, 6, r->particle_count, 0, 0);
    vkCmdEndRendering(r->cmd);
    // the vertex stage of the particles reads it as well as every lit pixel
    vk_barrier(r->cmd, s->picture.image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
               VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}
