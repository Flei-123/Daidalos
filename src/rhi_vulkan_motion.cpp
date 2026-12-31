#include "rhi_vulkan_motion.hpp"

#include "rhi_vulkan_fullscreen.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>
#include <cstddef>

namespace {

const uint32_t TILES_HIGH = 27;
const uint32_t SMALLEST_TILE = 8;       // pixels
const float LONGEST_WAY = 1.5f;         // in tiles: half of it, and the quarter tile the smear looks aside, reach no
                                        // farther than the next one
const float CUT = 1.0f;                 // metres of the smear: the camera has jumped, not moved
const float LONGEST_FRAME = 0.1f;       // seconds: a game that has halted does not draw its sparks across the picture
const float STREAK = 0.045f;            // seconds: EXPOSED in shaders/rain.vert

// The vertex, where the thing is, and where it was.
struct MovingLayout {
    VkVertexInputBindingDescription binds[3];
    VkVertexInputAttributeDescription attrs[14];
    MovingLayout() {
        binds[0] = { 0, sizeof(dai_vertex), VK_VERTEX_INPUT_RATE_VERTEX };
        attrs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_vertex, position) };
        attrs[1] = { 1, 0, VK_FORMAT_R32_SFLOAT, offsetof(dai_vertex, cap) };
        attrs[2] = { 2, 0, VK_FORMAT_R8G8B8A8_UINT, offsetof(dai_vertex, joints) };
        attrs[3] = { 3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_vertex, weights) };
        for (uint32_t b = 1; b <= 2; ++b) {
            binds[b] = { b, sizeof(dai_render_instance), VK_VERTEX_INPUT_RATE_INSTANCE };
            const uint32_t first = b * 5 - 1;
            attrs[first] = { first, b, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_render_instance, position) };
            attrs[first + 1] = { first + 1, b, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_render_instance, rotation) };
            attrs[first + 2] = { first + 2, b, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_render_instance, scale) };
            attrs[first + 3] = { first + 3, b, VK_FORMAT_R32_SFLOAT, offsetof(dai_render_instance, param) };
            attrs[first + 4] = { first + 4, b, VK_FORMAT_R32G32B32_UINT, offsetof(dai_render_instance, joint_offset) };
        }
    }
};

void remember(Motion *m, const Viewpoint &camera) {
    m->seen = mat_mul(camera.proj, camera.view);
    m->known = true;
    std::copy_n(camera.eye, 3, m->eye);
}

// For what is drawn smeared by itself: how long the shutter is open, and which way the
// camera has gone.
void shutter_uniforms(const dai_renderer *r, bool goes_on, Motion *m, FrameUBO *u) {
    const bool open = vk_motion_on(r) && m->seconds > 0.0f;
    if (!open || !goes_on) m->path.clear();     // also at the first frame of a shot, which smears nothing
    if (!open) return;
    // a picture of a film knows the moment before it and no more, or a part of a film would differ from the whole
    if (m->share >= 0.0f && r->gather.index == 0 && m->path.size() > 1) m->path.erase(m->path.begin(), m->path.end() - 1);
    for (Motion::Look &look : m->path) look.ago += m->seconds;
    m->path.push_back({ 0.0f, u->seen_now });
    while (m->path.size() > 2 && m->path[1].ago >= STREAK) m->path.erase(m->path.begin());
    const Motion::Look &oldest = m->path.front();
    u->seen_earlier = oldest.seen;
    u->shutter[0] = 1.0f / m->seconds;
    u->shutter[1] = std::min(m->seconds, LONGEST_FRAME) * r->active.motion_blur;
    u->shutter[2] = oldest.ago > 0.0f ? 1.0f / oldest.ago : 0.0f;
}

float longest_way(const dai_renderer *r) { return LONGEST_WAY * (float)vk_motion_tile(r); }

EffectRun camera_run(dai_renderer *r) {
    EffectRun run{ PASS_MOTION_CAMERA, &r->scene_effects->ways };
    run.inputs[1] = vk_effects_depth(r);
    run.push.settings[0] = r->active.motion_blur;
    run.push.settings[1] = longest_way(r);
    return run;
}

// Over the ways the camera gives everything.
void draw_things(dai_renderer *r, const MovingThings &moving) {
    if (moving.ranges.empty()) return;
    dai_scene_effects *e = r->scene_effects;
    EffectRun same = camera_run(r);     // its inputs and settings
    vk_view_pixels(r, 0, same.push.view);
    vk_color_back_to_target(r, e->ways.image);
    VkRenderingAttachmentInfo color{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
    color.imageView = e->ways.view;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo info{ VK_STRUCTURE_TYPE_RENDERING_INFO };
    info.renderArea = { { 0, 0 }, { r->width, r->height } };
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    vkCmdBeginRendering(r->cmd, &info);
    vk_set_view_rect(r, 0);
    const VkDescriptorSet sets[2] = { r->frame->dset, e->sets[r->slot][same.slot] };
    const uint32_t offset = 0;
    vkCmdBindDescriptorSets(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, e->layout, 0, 2, sets, 1, &offset);
    vkCmdPushConstants(r->cmd, e->layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(same.push), &same.push);
    const VkBuffer things = r->frame->instances.buf, buffers[3] = { r->vbo.buf, things, things };
    const VkDeviceSize offsets[3] = { 0, 0, (VkDeviceSize)moving.count * sizeof(dai_render_instance) };
    vkCmdBindVertexBuffers(r->cmd, 0, 3, buffers, offsets);
    vkCmdBindIndexBuffer(r->cmd, r->ibo.buf, 0, VK_INDEX_TYPE_UINT32);
    for (const DrawRange &g : moving.ranges) {
        const MeshEntry &mesh = r->meshes[g.mesh];
        if (!vk_bind_scene_pipeline(r, e->moving_things, vk_material_bits(r, g))) continue;
        vkCmdDrawIndexed(r->cmd, mesh.index_count, g.count, mesh.first_index, mesh.vertex_offset, g.first);
    }
    vkCmdEndRendering(r->cmd);
    vk_color_to_sampled(r, e->ways.image);
}

void find_longest(dai_renderer *r, EffectPass pass, const Image &ways, const Image *out, uint32_t read, uint32_t step,
                  uint32_t before) {
    EffectRun run{ pass, out };
    run.divisor = vk_motion_tile(r);
    run.inputs[0] = ways.view;
    run.push.settings[0] = (float)read;
    run.push.settings[1] = (float)step;
    run.push.settings[2] = (float)before;
    vk_effect_run(r, run);
}

// Whether `count` numbers at two places are not the same; numbers that are not there do not count.
bool differ(const std::vector<float> &all, size_t a, size_t b, size_t count) {
    return a != b && std::max(a, b) + count <= all.size() && std::memcmp(&all[a], &all[b], count * sizeof(float));
}

} // namespace

bool vk_motion_on(const dai_renderer *r) {
    return r->active.motion_blur > 0.0f && !r->view2_active && !vk_picture_aside(r);
}

uint32_t vk_motion_tile(const dai_renderer *r) { return std::max(SMALLEST_TILE, r->height / TILES_HIGH); }

bool vk_motion_ensure(dai_renderer *r) {
    return !vk_motion_on(r) || vk_motion_build(r);
}

bool vk_motion_build(dai_renderer *r) {
    dai_scene_effects *e = r->scene_effects;
    if (!e || e->moving_things) return true;
    static const MovingLayout layout;
    PipelineSpec s;
    s.vert = "motion_things.vert.spv";
    s.frag = "motion_things.frag.spv";
    s.layout = e->layout;
    s.binds = layout.binds; s.bind_count = 3;
    s.attrs = layout.attrs; s.attr_count = 14;
    s.depth_test = s.depth_write = false;
    s.depth = VK_FORMAT_UNDEFINED;
    s.color = WAYS_FORMAT;
    s.resolved = true;
    e->moving_things = vk_create_scene_pipeline(r, s, SCENE_FACE | SCENE_LIVING);
    if (e->moving_things) e->moving_things->looks = Looks::NotGlass;
    return e->moving_things != nullptr;
}

void vk_motion_uniforms(dai_renderer *r, FrameUBO *u) {
    if (vk_picture_aside(r)) return;
    const Viewpoint camera = vk_resting_viewpoint(r);
    Motion &m = r->motion;
    float moved = 0.0f;
    for (int i = 0; i < 3; ++i) moved += (camera.eye[i] - m.eye[i]) * (camera.eye[i] - m.eye[i]);
    const bool goes_on = m.known && sqrtf(moved) * r->active.motion_blur < CUT;
    const Mat4 before = m.seen;
    remember(&m, camera);
    u->seen_now = m.seen;
    u->seen_before = goes_on ? before : m.seen;
    shutter_uniforms(r, goes_on, &m, u);
}

bool vk_motion_has_moved(const dai_renderer *r, const dai_render_instance &now, uint32_t i) {
    const dai_render_instance &was = r->motion.earlier[i];
    // place, turn and size are the first of its fields
    if (std::memcmp(&now, &was, offsetof(dai_render_instance, color)) || now.param != was.param) return true;
    if (differ(r->joints, (size_t)now.joint_offset * 16, (size_t)was.joint_offset * 16, (size_t)now.joint_count * 16)) return true;
    return now.face && was.face && differ(r->faces, now.face - 1, was.face - 1, r->meshes[now.mesh].shapes);
}

void vk_motion_ways(dai_renderer *r, const MovingThings &moving) {
    dai_scene_effects *e = r->scene_effects;
    vk_effect_run(r, camera_run(r));
    draw_things(r, moving);
    const uint32_t tile = vk_motion_tile(r);
    find_longest(r, PASS_MOTION_TILES, e->ways, &e->tile_ways, tile, tile, 0);
    find_longest(r, PASS_MOTION_AROUND, e->tile_ways, &e->near_ways, 3, 1, 1);
}

EffectRun vk_motion_smear(dai_renderer *r) {
    EffectRun run{ PASS_MOTION_SMEAR, nullptr };
    run.inputs[1] = vk_effects_depth(r);
    run.inputs[2] = r->scene_effects->ways.view;
    run.inputs[3] = r->scene_effects->near_ways.view;
    run.push.settings[0] = (float)vk_motion_tile(r);
    run.push.settings[1] = vk_antialias_noise(r);
    return run;
}

void vk_motion_next(dai_renderer *r) {
    r->motion.earlier.clear();
    r->motion.seconds = 0.0f;
    r->motion.share = -1.0f;
}

extern "C" void dai_render_motion(dai_renderer *r, const dai_render_instance *earlier, uint32_t count,
                                  float seconds, float share) {
    if (!r) return;
    r->motion.seconds = seconds;
    r->motion.share = share;
    r->motion.earlier.assign(earlier, earlier + (earlier ? count : 0));
}

extern "C" void dai_render_motion_begins(dai_renderer *r) {
    if (!r) return;
    remember(&r->motion, vk_resting_viewpoint(r));
    r->motion.path = { { 0.0f, r->motion.seen } };
}
