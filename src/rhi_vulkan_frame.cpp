// Daidalos - Vulkan 1.3 backend: one frame.
//
//   1. cull, pick levels of detail, sort into draw calls
//   2. depth only passes from the sun and the spot lights -> shadow maps
//   3. the scene (sky, meshes, particles) into the HDR target
//   4. optional effects on it (rhi_vulkan_effects.cpp, _antialias.cpp)
//   5. output: tone map, lines, UI (rhi_vulkan_output.cpp)
//   6. optional post chain, then copy to the readback buffer
//
// Everything is submitted and waited on inside this call: the renderer is a
// screenshot machine first and a real time loop second, which is what makes
// it testable.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_water.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>

namespace {

float view_aspect(const dai_renderer *r, const float *clip) {
    // The aspect belongs to the rectangle the world is drawn into, not to the
    // frame - a scene window that is 800x600 on a 3440x1440 desktop is not a
    // 21:9 camera.
    float w = clip[2] > 0.0f ? clip[2] : (float)r->width;
    float h = clip[3] > 0.0f ? clip[3] : (float)r->height;
    return w / h;
}

void set_camera_fields(FrameUBO *u, const Mat4 &view, const Mat4 &viewproj, const float *eye) {
    u->viewproj = viewproj;
    if (!mat_invert(viewproj, &u->invviewproj)) u->invviewproj = mat_identity();
    for (int i = 0; i < 3; ++i) u->cam_pos[i] = eye[i];
    // billboard basis: the view matrix rows are the camera axes in world space
    u->cam_right[0] = view.m[0]; u->cam_right[1] = view.m[4]; u->cam_right[2] = view.m[8];
    u->cam_up[0] = view.m[1];    u->cam_up[1] = view.m[5];    u->cam_up[2] = view.m[9];
}

FrameUBO scene_uniforms(const dai_renderer *r, const ShadowSetup &shadow, uint32_t casters) {
    FrameUBO u{};
    for (uint32_t c = 0; c < DAI_SHADOW_CASCADES; ++c) {
        u.lightviewproj[c] = shadow.viewproj[c < r->cascades ? c : r->cascades - 1];
        u.cascade_split[c] = shadow.splits[c + 1 <= r->cascades ? c + 1 : r->cascades];
    }
    for (uint32_t i = 0; i < shadow.spots; ++i) {
        u.spot_viewproj[i] = shadow.viewproj[DAI_SHADOW_CASCADES + i];
        u.spot_texel[i] = shadow.spot_texel[i];
    }
    u.cascade_split[3] = (float)r->light_count;      // w carries the light count
    for (int i = 0; i < 3; ++i) {
        u.sun_dir[i] = r->sun_dir[i];
        u.sun_color[i] = r->sun_color[i];
        u.sky_color[i] = r->sky_color[i];
        u.ground_color[i] = r->ground_color[i];
        u.fog_color[i] = r->fog_color[i];
    }
    u.sun_dir[3] = r->sun_intensity;
    u.sun_color[3] = 1.0f / (float)r->shadow_size;
    u.sky_color[3] = r->ambient;
    u.ground_color[3] = r->fog_density;
    u.ground_fog[0] = r->ground_fog;
    u.ground_fog[1] = 1.0f / r->ground_fog_height;
    if (shadow.rain) u.rain_viewproj = shadow.viewproj[DAI_RAIN_VIEW];
    u.weather[0] = r->wetness; u.weather[1] = r->rain; u.weather[2] = r->rain_seconds;
    u.cam_pos[3] = (r->shadows && (casters || r->terrain)) ? 1.0f : 0.0f;
    u.quality[0] = r->quality == DAI_QUALITY_LOW ? 1.0f : 2.0f;
    u.quality[1] = r->quality == DAI_QUALITY_LOW ? 0.0f : 16.0f;
    vk_baked_light_uniforms(r, &u);
    vk_reflection_probes_uniforms(r, &u);
    vk_sky_uniforms(r, &u);
    if (u.cam_pos[3] > 0.0f && std::getenv("DAI_DEBUG_SHADOW")) u.cam_pos[3] = 2.0f;
    return u;
}

// All views share sun, fog and shadow cascades; each has its own camera.
void write_uniforms(dai_renderer *r, const ShadowSetup &shadow, uint32_t casters, const Reflection *mirror) {
    FrameUBO u = scene_uniforms(r, shadow, casters);
    float aspect = view_aspect(r, r->world_clip);
    Mat4 camera = vk_camera_viewproj(r, aspect);
    vk_antialias_jitter(r, &camera);
    set_camera_fields(&u, mat_look_at(r->eye, r->target, r->up), camera, r->eye);
    std::memcpy(r->ubo.mapped, &u, sizeof(u));
    if (mirror) {
        FrameUBO m = u;
        set_camera_fields(&m, mirror->view, mirror->viewproj, mirror->eye);
        if (!mat_invert(mirror->ray_viewproj, &m.invviewproj)) m.invviewproj = mat_identity();
        std::memcpy((char *)r->ubo.mapped + DAI_UBO_REFLECTION * r->ubo_stride, &m, sizeof(m));
    }
    if (!r->view2_active) return;

    float aspect2 = view_aspect(r, r->view2_clip);
    Mat4 proj = r->view2_ortho > 0.0f
        ? mat_ortho(-r->view2_ortho * aspect2, r->view2_ortho * aspect2,
                    -r->view2_ortho, r->view2_ortho, r->znear, r->zfar)
        : mat_perspective(r->view2_fov, aspect2, r->znear, r->zfar);
    Mat4 view = mat_look_at(r->view2_eye, r->view2_target, r->view2_up);
    set_camera_fields(&u, view, mat_mul(proj, view), r->view2_eye);
    std::memcpy((char *)r->ubo.mapped + r->ubo_stride, &u, sizeof(u));
}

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
VkRenderingAttachmentInfo color_attachment(const Image &image, const Image &ms) {
    VkRenderingAttachmentInfo ca{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    const bool msaa = ms.view != VK_NULL_HANDLE;
    ca.imageView = msaa ? ms.view : image.view;
    ca.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    ca.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    ca.storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    if (msaa) {
        ca.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        ca.resolveImageView = image.view;
        ca.resolveImageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    return ca;
}

VkRenderingAttachmentInfo depth_attachment(const dai_renderer *r) {
    // Depth survives the pass only when the line overlay will test against it
    // or an effect reads it; storing multisampled depth is real bandwidth on
    // integrated graphics.
    const bool effects = vk_effects_need_depth(r), msaa = r->samples != VK_SAMPLE_COUNT_1_BIT;
    VkRenderingAttachmentInfo da{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    da.imageView = r->depth.view; da.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    da.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    da.storeOp = r->lines_count || (effects && !msaa) ? VK_ATTACHMENT_STORE_OP_STORE
                                                      : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    da.clearValue.depthStencil = { 1.0f, 0 };
    if (effects && msaa) {
        // an average of two depths is a surface that exists nowhere
        da.resolveMode = VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
        da.resolveImageView = r->scene_effects->depth.view;
        da.resolveImageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
    }
    return da;
}

void begin_scene_pass(dai_renderer *r) {
    const dai_scene_effects *e = r->scene_effects;
    const bool has_surface = vk_effects_need_surface(r);
    if (has_surface) r->scene_pass |= SCENE_SURFACE;
    for (const Image *img : { &r->hdr, &r->hdr_ms }) attach_target(r, *img, VK_IMAGE_ASPECT_COLOR_BIT);
    attach_target(r, r->depth, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (vk_effects_need_depth(r)) attach_target(r, e->depth, VK_IMAGE_ASPECT_DEPTH_BIT);

    VkRenderingAttachmentInfo color[2] = { color_attachment(r->hdr, r->hdr_ms), {} };
    float clear[3];
    vk_display_to_scene(r->clear, r->exposure, clear);
    color[0].clearValue.color = { { clear[0], clear[1], clear[2], 1.0f } };
    if (has_surface) {
        for (const Image *img : { &e->surface, &e->surface_ms }) attach_target(r, *img, VK_IMAGE_ASPECT_COLOR_BIT);
        color[1] = color_attachment(e->surface, e->surface_ms);
        color[1].clearValue.color = { { 0.5f, 0.5f, 0.5f, 1.0f } };     // reflects nothing
    }
    const VkRenderingAttachmentInfo depth = depth_attachment(r);

    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    ri.renderArea = { { 0, 0 }, { r->width, r->height } };
    ri.layerCount = 1;
    ri.colorAttachmentCount = has_surface ? 2 : 1;
    ri.pColorAttachments = color;
    ri.pDepthAttachment = &depth;
    vkCmdBeginRendering(r->cmd, &ri);
}

void draw_meshes(dai_renderer *r, ScenePipeline *pipe, const std::vector<DrawRange> &ranges) {
    if (ranges.empty()) return;
    if (!vk_bind_scene_pipeline(r, pipe)) return;
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { r->vbo.buf, r->inst.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    uint32_t bound_material = 0xFFFFFFFFu;
    for (const DrawRange &g : ranges) {
        if (g.material != bound_material) {
            const MaterialEntry &mat = r->materials[g.material];
            vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1,
                                    &mat.set, 0, nullptr);
            vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(MaterialPush), &mat.p);
            bound_material = g.material;
        }
        const MeshEntry &me = r->meshes[g.mesh];
        vkCmdDrawIndexed(r->cmd, me.index_count, g.count, me.first_index, me.vertex_offset, g.first);
    }
}

// Transparent, depth tested against the opaque scene, never writing depth.
void draw_particles(dai_renderer *r) {
    if (!r->particle_count) return;
    if (!vk_bind_scene_pipeline(r, r->pipe_particle)) return;
    const MaterialEntry &pm = r->materials[r->particle_material < r->materials.size() ? r->particle_material : 0];
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1, &pm.set, 0, nullptr);
    MaterialPush pc{};
    pc.base_color[0] = r->particle_atlas[0];   // atlas columns
    pc.base_color[1] = r->particle_atlas[1];   // atlas rows
    pc.base_color[2] = r->particle_atlas[2];   // 1 = sample the atlas
    vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(MaterialPush), &pc);
    VkDeviceSize poff = 0;
    vkCmdBindVertexBuffers(r->cmd, 0, 1, &r->particles.buf, &poff);
    vkCmdDraw(r->cmd, 6, r->particle_count, 0, 0);
}

void draw_sky(dai_renderer *r) {
    if (!r->sky_enabled) return;
    if (!vk_bind_scene_pipeline(r, r->pipe_sky)) return;
    vkCmdDraw(r->cmd, 3, 1, 0, 0);
}

void bind_view(dai_renderer *r, uint32_t ubo_offset) {
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->dset, 1, &ubo_offset);
}

// Everything the water mirrors. false = the mirrored targets are unavailable.
bool record_mirror(dai_renderer *r, const DrawList &draws) {
    if (!vk_reflection_begin(r)) return false;
    uint32_t dyn = DAI_UBO_REFLECTION * r->ubo_stride;
    bind_view(r, dyn);
    draw_sky(r);
    vk_terrain_draw(r, TerrainView::Reflection, -1, dyn);
    bind_view(r, dyn);
    draw_meshes(r, r->pipe_mesh, draws.mirror);
    draw_particles(r);
    vk_reflection_end(r);
    return true;
}

// One world pass per view: view 0 is the Scene (editor camera), view 1 the
// Game panel next to it (game camera).
void record_scene(dai_renderer *r, const DrawList &draws, bool mirrored) {
    begin_scene_pass(r);
    for (int view = 0; view < vk_view_count(r); ++view) {
        if (!vk_set_view_rect(r, view)) continue;
        uint32_t dyn = (uint32_t)view * r->ubo_stride;
        bind_view(r, dyn);
        draw_sky(r);
        vk_terrain_draw(r, TerrainView::Camera, -1, dyn);
        bind_view(r, dyn);
        draw_meshes(r, r->pipe_mesh, draws.color);
        vk_water_draw(r, dyn, mirrored && view == 0);
        bind_view(r, dyn);
        draw_meshes(r, r->pipe_glass, draws.glass);
        draw_particles(r);
        vk_rain_draw(r);
    }
    vkCmdEndRendering(r->cmd);
}

uint32_t record_shadows(dai_renderer *r, const DrawList &draws, const ShadowSetup &shadow) {
    uint32_t drawn = vk_shadow_maps_record(r, &r->sun_maps, 0, r->cascades, draws, shadow);
    if (shadow.spots)
        drawn += vk_shadow_maps_record(r, &r->spot_maps, DAI_SHADOW_CASCADES, shadow.spots, draws, shadow);
    if (shadow.rain) drawn += vk_shadow_maps_record(r, &r->rain_cover, DAI_RAIN_VIEW, 1, draws, shadow);
    return drawn;
}

// From the lit scene to the picture the overlays are drawn on.
void record_picture(dai_renderer *r) {
    const Image *scene = vk_effects_record(r);
    const Image *glow = vk_bloom_record(r, *scene);
    const LitPicture lit{ scene->view, glow ? glow->view : VK_NULL_HANDLE };
    const Image *smoothed = vk_antialias_record(r, lit);
    vk_effects_finish(r);
    vk_output_record(r, smoothed ? LitPicture{ smoothed->view } : lit, smoothed != nullptr);
}

void record_readback(dai_renderer *r) {
    // Post processing goes HERE: after the UI, before the frame leaves the
    // GPU. It returns the image the readback must now come from - post_rt when
    // the chain ran, color_rt when it did not. With dai_postfx.enabled == 0
    // this records nothing at all.
    VkImage src = vk_post_record(r);
    // vk_post_record already left post_rt in TRANSFER_SRC.
    if (src == r->color_rt.image)
        vk_barrier(r->cmd, r->color_rt.image, VK_IMAGE_ASPECT_COLOR_BIT,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { r->width, r->height, 1 };
    vkCmdCopyImageToBuffer(r->cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, r->readback.buf, 1, &region);
}

void count_statistics(dai_renderer *r, const DrawList &draws, uint32_t shadow_maps_drawn) {
    r->last_draws = (uint32_t)(draws.color.size() + draws.glass.size()) + shadow_maps_drawn;
    r->last_triangles = 0;
    for (const std::vector<DrawRange> *ranges : { &draws.color, &draws.glass })
        for (const DrawRange &g : *ranges) r->last_triangles += r->meshes[g.mesh].index_count / 3 * g.count;
    vk_terrain_statistics(r, &r->last_draws, &r->last_triangles);
}

} // namespace

Mat4 vk_camera_viewproj(const dai_renderer *r, float aspect) {
    Mat4 proj = r->ortho_size > 0.0f
        ? mat_ortho(-r->ortho_size * aspect, r->ortho_size * aspect,
                    -r->ortho_size, r->ortho_size, r->znear, r->zfar)
        : mat_perspective(r->fov, aspect, r->znear, r->zfar);
    return mat_mul(proj, mat_look_at(r->eye, r->target, r->up));
}

void vk_set_full_viewport(VkCommandBuffer cb, uint32_t w, uint32_t h) {
    VkViewport vp{ 0, 0, (float)w, (float)h, 0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, { w, h } };
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, &sc);
}

int vk_view_count(const dai_renderer *r) { return r->view2_active ? 2 : 1; }

bool vk_set_view_rect(dai_renderer *r, int view) {
    const float *clip = view == 0 ? r->world_clip : r->view2_clip;
    if (clip[2] <= 0.0f || clip[3] <= 0.0f) {
        if (view > 0) return false;   // a view without a rectangle draws nothing
        vk_set_full_viewport(r->cmd, r->width, r->height);
        return true;
    }
    VkViewport vp{ clip[0], clip[1], clip[2], clip[3], 0.0f, 1.0f };
    // Truncating a fractional body rect shaved up to 2 px off the bottom of the
    // scene view. Floor the origin, ceil the far edge - the UI pass draws over
    // any overlap anyway.
    int32_t sx = (int32_t)floorf(clip[0]), sy = (int32_t)floorf(clip[1]);
    int32_t ex = (int32_t)ceilf(clip[0] + clip[2]), ey = (int32_t)ceilf(clip[1] + clip[3]);
    VkRect2D sc{ { sx, sy }, { (uint32_t)(ex - sx), (uint32_t)(ey - sy) } };
    vkCmdSetViewport(r->cmd, 0, 1, &vp);
    vkCmdSetScissor(r->cmd, 0, 1, &sc);
    return true;
}

extern "C" dai_result dai_render_frame(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (count && !inst) return DAI_ERR_INVALID_ARG;
    auto t0 = std::chrono::high_resolution_clock::now();

    float aspect = view_aspect(r, r->world_clip);
    Reflection mirror{};
    bool mirrored = vk_reflection_camera(r, aspect, &mirror);
    const Mat4 *mirror_vp = mirrored ? &mirror.viewproj : nullptr;

    const bool effects_ready = vk_effects_prepare(r);
    const Mat4 camera = vk_camera_viewproj(r, aspect);
    ShadowSetup shadow{};
    vk_shadow_fit(r, aspect, &shadow);
    vk_spot_shadow_fit(r, camera, &shadow);
    vk_rain_cover_fit(r, &shadow);
    r->scene_pass = (shadow.spots ? SCENE_SPOT_SHADOWS : 0) | (vk_baked_light_active(r) ? SCENE_BAKED_LIGHT : 0)
                  | (vk_reflection_probes_active(r) ? SCENE_REFLECTION_PROBES : 0)
                  | (r->wetness > 0.0f && shadow.rain ? SCENE_WET : 0);
    DrawList draws;
    if (!vk_build_draw_list(r, inst, count, shadow, mirror_vp, &draws)) return DAI_ERR_OUT_OF_MEMORY;
    if (!vk_terrain_prepare(r, camera, mirror_vp)) return DAI_ERR_OUT_OF_MEMORY;
    write_uniforms(r, shadow, draws.casters, mirrored ? &mirror : nullptr);

    vkResetFences(r->dev, 1, &r->fence);
    vkResetCommandBuffer(r->cmd, 0);
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(r->cmd, &bi);
    vk_timing_begin(r);
    uint32_t shadow_maps_drawn = record_shadows(r, draws, shadow);
    if (mirrored) mirrored = record_mirror(r, draws);
    // after the mirrored targets exist, so the surface can be pointed at them
    bool water_ready = vk_water_prepare(r);
    record_scene(r, draws, mirrored);
    record_picture(r);
    record_readback(r);
    vk_timing_end(r);
    vkEndCommandBuffer(r->cmd);

    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1; si.pCommandBuffers = &r->cmd;
    if (vkQueueSubmit(r->queue, 1, &si, r->fence) != VK_SUCCESS) return DAI_ERR_STATE;
    vkWaitForFences(r->dev, 1, &r->fence, VK_TRUE, UINT64_MAX);

    r->last_ms = std::chrono::duration<double, std::milli>(
        std::chrono::high_resolution_clock::now() - t0).count();
    vk_timing_collect(r);
    count_statistics(r, draws, shadow_maps_drawn);
    r->have_frame = true;
    r->view2_active = 0;   // the host re-arms the second view every frame
    const char *missing = !water_ready ? "water" : !effects_ready ? "render effects"
                        : r->pipeline_missing ? "a pipeline" : nullptr;
    r->pipeline_missing = false;
    if (missing) {
        std::snprintf(r->err, sizeof(r->err), "%s could not be created", missing);
        return DAI_ERR_STATE;
    }
    return DAI_OK;
}
