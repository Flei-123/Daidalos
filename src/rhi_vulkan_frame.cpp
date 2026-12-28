// Daidalos - Vulkan 1.3 backend: one frame.
//
//   1. cull, pick levels of detail, sort into draw calls
//   2. depth only passes from the sun and the spot lights -> shadow maps
//   3. the scene (sky, meshes, rain) into the HDR target
//   4. particles and optional effects on it (rhi_vulkan_effects.cpp, _antialias.cpp)
//   5. output: tone map, lines, UI (rhi_vulkan_output.cpp)
//   6. optional post chain
//
// The call returns once the GPU has the work, not when it is done
// (rhi_vulkan_frames.hpp). Reading the picture back waits for it.

#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_lamp_grid.hpp"
#include "rhi_vulkan_particles.hpp"
#include "rhi_vulkan_pipeline.hpp"
#include "rhi_vulkan_bounce.hpp"
#include "rhi_vulkan_rays.hpp"
#include "rhi_vulkan_side_view.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_water.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace {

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
    for (const Image *img : { &r->hdr, &r->hdr_ms }) attach_target(r, *img, VK_IMAGE_ASPECT_COLOR_BIT);
    attach_target(r, r->depth, VK_IMAGE_ASPECT_DEPTH_BIT);
    if (vk_effects_need_depth(r)) attach_target(r, r->scene_effects->depth, VK_IMAGE_ASPECT_DEPTH_BIT);

    VkRenderingAttachmentInfo color = color_attachment(r->hdr, r->hdr_ms);
    float clear[3];
    vk_display_to_scene(r, r->clear, clear);
    color.clearValue.color = { { clear[0], clear[1], clear[2], 1.0f } };
    const VkRenderingAttachmentInfo depth = depth_attachment(r);

    VkRenderingInfo ri{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    // the view on a screen is a corner of the targets, the rest is not worth clearing
    ri.renderArea = r->side_view ? VkRect2D{ { 0, 0 }, { (uint32_t)r->world_clip[2], (uint32_t)r->world_clip[3] } }
                                 : VkRect2D{ { 0, 0 }, { r->width, r->height } };
    ri.layerCount = 1;
    ri.colorAttachmentCount = 1;
    ri.pColorAttachments = &color;
    ri.pDepthAttachment = &depth;
    vkCmdBeginRendering(r->cmd, &ri);
}

// What is cut out or fades has to find its holes before its depth is known. For a
// card that is cheap and saves lighting every card behind it; the leaves of a tree
// close by cost more in triangles than they save, those are drawn once.
enum class Part { All, Solid, Card, CutOut };
const uint32_t CARD_TRIANGLES = 32;

bool belongs_to(const dai_renderer *r, const DrawRange &g, Part part) {
    if (part == Part::All) return true;
    if (!vk_cut_out(r, g)) return part == Part::Solid;
    return part == (r->meshes[g.mesh].index_count <= CARD_TRIANGLES * 3 ? Part::Card : Part::CutOut);
}

void draw_meshes(dai_renderer *r, ScenePipeline *pipe, const std::vector<DrawRange> &ranges, Part part = Part::All) {
    if (std::none_of(ranges.begin(), ranges.end(), [&](const DrawRange &g) { return belongs_to(r, g, part); })) return;
    VkDeviceSize off[2] = { 0, 0 };
    VkBuffer bufs[2] = { r->vbo.buf, r->frame->instances.buf };
    vkCmdBindVertexBuffers(r->cmd, 0, 2, bufs, off);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    const uint32_t NOTHING = 0xFFFFFFFFu;
    uint32_t bound_material = NOTHING, bound_bits = NOTHING;
    for (const DrawRange &g : ranges) {
        if (!belongs_to(r, g, part)) continue;
        const MaterialEntry &mat = r->materials[g.material];
        const uint32_t bits = vk_material_bits(r, g) & pipe->reads;
        if (bits != bound_bits && !vk_bind_scene_pipeline(r, pipe, bits)) continue;
        bound_bits = bits;
        if (g.material != bound_material) {
            vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 1, 1,
                                    &mat.set, 0, nullptr);
            vkCmdPushConstants(r->cmd, r->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(MaterialPush), &mat.p);
            bound_material = g.material;
        }
        const MeshEntry &me = r->meshes[g.mesh];
        // only where the depth is known: before that a wall hides nothing yet
        const bool asked = pipe == r->pipe_known && vk_sight_ask(r, mat);
        vkCmdDrawIndexed(r->cmd, me.index_count, g.count, me.first_index, me.vertex_offset, g.first);
        if (asked) vk_sight_asked(r);
    }
}

void draw_sky(dai_renderer *r) {
    if (!r->sky_enabled) return;
    if (!vk_bind_scene_pipeline(r, r->pipe_sky)) return;
    vkCmdDraw(r->cmd, 3, 1, 0, 0);
}

void bind_view(dai_renderer *r, uint32_t ubo_offset) {
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &r->frame->dset, 1, &ubo_offset);
    vk_rays_bind(r, r->layout, r->scene_pass & SCENE_RAYS);
}

// Everything the water mirrors. false = the mirrored targets are unavailable.
bool record_mirror(dai_renderer *r, const DrawList &draws) {
    if (!vk_reflection_begin(r)) return false;
    // Mirrors within the mirrored scene are lost in the waves, but there is no depth
    // pass here: every leaf of a forest would send its rays, seen or not.
    const uint32_t scene_pass = r->scene_pass;
    r->scene_pass &= ~SCENE_RAYS;
    uint32_t dyn = DAI_UBO_REFLECTION * r->ubo_stride;
    bind_view(r, dyn);
    vk_terrain_draw(r, TerrainView::Reflection, -1, dyn);
    bind_view(r, dyn);
    draw_meshes(r, r->pipe_mesh, draws.mirror);
    draw_sky(r);
    draw_meshes(r, r->pipe_glass, draws.mirror_glass);
    vk_particles_draw(r);
    r->scene_pass = scene_pass;
    vk_reflection_end(r);
    return true;
}

// One world pass per view: view 0 is the Scene (editor camera), view 1 the
// Game panel next to it (game camera).
void record_scene(dai_renderer *r, const DrawList &draws, bool mirrored) {
    begin_scene_pass(r);
    for (int view = 0; view < vk_view_count(r); ++view) {
        if (!vk_set_view_rect(r, view)) continue;
        bind_view(r, (uint32_t)view * r->ubo_stride);
        draw_meshes(r, r->pipe_depth, draws.color, Part::Solid);
        draw_meshes(r, r->pipe_holes, draws.color, Part::Card);
    }
    vk_timing_mark(r, "depth");
    for (int view = 0; view < vk_view_count(r); ++view) {
        if (!vk_set_view_rect(r, view)) continue;
        uint32_t dyn = (uint32_t)view * r->ubo_stride;
        vk_terrain_draw(r, TerrainView::Camera, -1, dyn);
        bind_view(r, dyn);
        draw_meshes(r, r->pipe_known, draws.color, Part::Solid);
        draw_meshes(r, r->pipe_known, draws.color, Part::Card);
        draw_meshes(r, r->pipe_mesh, draws.color, Part::CutOut);
        draw_sky(r);
        vk_water_draw(r, view, mirrored);
        bind_view(r, dyn);
        draw_meshes(r, r->pipe_glass, draws.glass);
        vk_rain_draw(r);
    }
    vkCmdEndRendering(r->cmd);
}

uint32_t record_shadows(dai_renderer *r, DrawList &draws, const ShadowSetup &shadow) {
    r->last_shadow_triangles = 0;
    uint32_t drawn = vk_shadow_maps_record(r, r->sun, 0, r->cascades, draws, shadow);
    if (shadow.lamps)
        drawn += vk_shadow_maps_record(r, r->lamps, DAI_SHADOW_CASCADES, shadow.lamps, draws, shadow);
    if (shadow.rain) drawn += vk_shadow_maps_record(r, &r->rain_cover, DAI_RAIN_VIEW, 1, draws, shadow);
    return drawn;
}

// From the lit scene to the picture the overlays are drawn on.
void record_picture(dai_renderer *r) {
    const Image *scene = vk_effects_record(r);
    const Image *glow = vk_bloom_record(r, *scene);
    if (glow) vk_timing_mark(r, "bloom");
    const LitPicture lit{ scene->view, glow ? glow->view : VK_NULL_HANDLE };
    const Image *smoothed = vk_antialias_record(r, lit);
    if (smoothed) vk_timing_mark(r, "antialias");
    vk_effects_finish(r);
    const SourceState state = !smoothed ? SourceState::Linear
                            : r->scene_effects->averaged ? SourceState::Averaged : SourceState::ToneMapped;
    vk_output_record(r, smoothed ? LitPicture{ smoothed->view } : lit, state);
    vk_timing_mark(r, "output");
}

// The look, if there is one, comes after the UI. Whatever image the frame ends
// in waits to be copied or shown: vk_present_image().
void record_finish(dai_renderer *r) {
    if (vk_post_record(r) != r->color_rt.image) {
        vk_timing_mark(r, "post");
        return;
    }
    vk_barrier(r->cmd, r->color_rt.image, VK_IMAGE_ASPECT_COLOR_BIT,
               VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
               VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
               VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
}

uint32_t triangles_of(const dai_renderer *r, const std::vector<DrawRange> &ranges) {
    uint32_t sum = 0;
    for (const DrawRange &g : ranges) sum += r->meshes[g.mesh].index_count / 3 * g.count;
    return sum;
}

void count_statistics(dai_renderer *r, const DrawList &draws, uint32_t shadow_maps_drawn) {
    r->last_draws = (uint32_t)(draws.color.size() + draws.glass.size()) + shadow_maps_drawn;
    r->last_triangles = triangles_of(r, draws.color) + triangles_of(r, draws.glass);
    r->last_mirror_triangles = triangles_of(r, draws.mirror) + triangles_of(r, draws.mirror_glass);
    vk_terrain_statistics(r, &r->last_draws, &r->last_triangles);
}

} // namespace

// What the host has set since the last frame, into the slot of this one.
static void upload_lamps(dai_renderer *r, const GpuBuffer &to) {
    if (!r->light_count) return;
    LampGrid grid;
    vk_lamp_grid_fill(r->lights.data(), r->light_count, &grid);
    vk_upload(r, to, 0, &grid, sizeof(grid));
    vk_upload(r, to, sizeof(grid), r->lights.data(), r->light_count * sizeof(GpuLight));
}

bool vk_upload_host_state(dai_renderer *r) {
    FrameSlot &f = *r->frame;
    const VkBufferUsageFlags verts = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    vk_upload(r, f.joints, 0, r->joints.data(), r->joints.size() * sizeof(float));
    upload_lamps(r, f.lights);
    return vk_frame_upload(r, &f.particles, verts, r->particles.data(), r->particle_count * sizeof(dai_particle)) &&
           vk_frame_upload(r, &f.lines, verts, r->lines.data(), r->lines_count * 3 * sizeof(float)) &&
           vk_frame_upload(r, &f.ui_verts, verts, r->ui_verts.data(), (size_t)r->ui_vertex_count * DAI_UI_VERTEX_SIZE);
}

void vk_set_full_viewport(VkCommandBuffer cb, uint32_t w, uint32_t h) {
    VkViewport vp{ 0, 0, (float)w, (float)h, 0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, { w, h } };
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, &sc);
}

int vk_view_count(const dai_renderer *r) { return r->view2_active ? 2 : 1; }

void vk_view_pixels(const dai_renderer *r, int view, float rect[4]) {
    const float *clip = view == 0 ? r->world_clip : r->view2_clip;
    const float whole[4] = { 0.0f, 0.0f, (float)r->width, (float)r->height };
    std::copy_n(clip[2] <= 0.0f || clip[3] <= 0.0f ? whole : clip, 4, rect);
}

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

static dai_result no_memory(dai_renderer *r, const char *for_what) {
    std::snprintf(r->err, sizeof(r->err), "no memory for %s", for_what);
    return DAI_ERR_OUT_OF_MEMORY;
}

extern "C" dai_result dai_render_frame(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    if (!r) return DAI_ERR_INVALID_ARG;
    if (count && !inst) return DAI_ERR_INVALID_ARG;
    auto t0 = std::chrono::high_resolution_clock::now();

    vk_frame_next(r);
    if (!vk_sun_shadow_choose(r)) return no_memory(r, "the shadows of the sun");
    const bool effects_ready = vk_effects_prepare(r);
    vk_particles_prepare(r);
    vk_display_prepare(r);      // after the effects: its pictures undo their tone curve

    const float aspect = vk_view_aspect(r);
    Reflection mirror{};
    bool mirrored = vk_reflection_camera(r, aspect, &mirror);
    const Mat4 *mirror_vp = mirrored ? &mirror.viewproj : nullptr;

    const Mat4 camera = vk_camera_viewproj(r, aspect);
    ShadowSetup shadow{};
    vk_shadow_fit(r, aspect, &shadow);
    vk_lamp_shadow_fit(r, camera, &shadow);
    vk_rain_cover_fit(r, &shadow);
    vk_smoke_shadow_fit(r, &shadow);
    r->scene_pass = (shadow.lamps ? SCENE_SPOT_SHADOWS : 0) | (vk_baked_light_active(r) ? SCENE_BAKED_LIGHT : 0)
                  | (vk_reflection_probes_active(r) ? SCENE_REFLECTION_PROBES : 0)
                  | ((r->wetness > 0.0f && shadow.rain) || r->storm.spot_count ? SCENE_WET : 0) | (vk_has_haze(r) ? SCENE_HAZE : 0)
                  | (vk_area_lamps_active(r) ? SCENE_AREA_LAMPS : 0)
                  | (vk_painted_sky_active(r) ? SCENE_PAINTED_SKY : 0) | (r->air_on ? SCENE_AIR : 0)
                  | (vk_ground_detailed(r) ? SCENE_DETAILED_GROUND : 0)
                  | (shadow.smoke ? SCENE_SMOKE_SHADOW : 0);
    const bool mirrors = !r->side_view && vk_rays_active(r);
    const bool rays_ready = !r->side_view && (mirrors || vk_bounce_active(r)) && vk_rays_prepare(r, inst, count);
    if (mirrors && rays_ready) r->scene_pass |= SCENE_RAYS;
    r->scene_pass |= vk_bounce_prepare(r, rays_ready);
    DrawList draws;
    if (!vk_build_draw_list(r, inst, count, shadow, mirrored ? &mirror : nullptr, &draws)) return no_memory(r, "the list of what is drawn");
    if (!vk_terrain_prepare(r, camera, mirror_vp) || !vk_upload_host_state(r)) return no_memory(r, "what the frame uploads");
    vk_write_uniforms(r, shadow, draws.casters, mirrored ? &mirror : nullptr);
    const bool water_ready = vk_water_make(r);

    vk_frame_begin(r);
    vk_display_record(r);       // first: rays copy the pictures they show
    if (rays_ready) vk_rays_record(r);
    uint32_t shadow_maps_drawn = record_shadows(r, draws, shadow);
    if (shadow.smoke) vk_smoke_shadow_record(r);
    vk_timing_mark(r, "shadows");
    if (rays_ready && vk_bounce_active(r)) {
        vk_bounce_record(r);
        vk_timing_mark(r, "bounce");
    }
    if (mirrored) {
        mirrored = record_mirror(r, draws);
        vk_timing_mark(r, "mirror");
    }
    // after the mirrored targets exist, so the surface can be pointed at them
    if (water_ready) vk_water_prepare(r, mirrored ? &mirror : nullptr);
    record_scene(r, draws, mirrored);
    vk_timing_mark(r, "scene");
    if (r->side_view) {
        vk_side_view_record(r);
    } else {
        record_picture(r);
        record_finish(r);
    }
    if (!vk_frame_submit(r)) return DAI_ERR_STATE;

    r->last_ms = std::chrono::duration<double, std::milli>(
        std::chrono::high_resolution_clock::now() - t0).count();
    count_statistics(r, draws, shadow_maps_drawn);
    if (!r->side_view) r->have_frame = true;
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

extern "C" void dai_render_moment(dai_renderer *r, uint32_t number) {
    if (r) r->moment = number;
}

extern "C" dai_result dai_render_still(dai_renderer *r, const dai_render_instance *inst, uint32_t count) {
    if (!r) return DAI_ERR_INVALID_ARG;
    vk_antialias_cut(r);
    vk_bounce_still(r, true);
    dai_result result = dai_render_frame(r, inst, count);
    while (result == DAI_OK && vk_antialias_unfinished(r)) result = dai_render_frame(r, inst, count);
    vk_bounce_still(r, false);
    return result;
}
