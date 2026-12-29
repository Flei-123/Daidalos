// Edge smoothing between tone mapping and the overlays, so text and lines stay
// sharp: within one picture (shaders/fxaa.frag) or over many
// (shaders/temporal.frag).
//
// For the latter each frame is drawn shifted by a different part of a pixel.
// Which frame gets which shift depends only on how many frames went before since
// the last cut, so the same sequence of frames always gives the same pictures.

#include "halton.hpp"
#include "rhi_vulkan_effects.hpp"

namespace {

const uint32_t SHIFTS = 8;
const uint32_t NOISE_PATTERNS = 16;
const uint32_t STILL_FRAMES = 16;       // every shift twice, every noise pattern once
const float LEAST_WEIGHT = 0.1f;        // of a new frame: more history would lag behind light that changes
const float CAMERA_CUT = 1.0f;          // metres from one frame to the next

// The view matrices are combined before the projection comes in: both hold world
// coordinates, and rounding their small difference would move the picture.
Mat4 way_back(const dai_scene_effects &e, const Mat4 &view, const Mat4 &proj) {
    if (!std::memcmp(&view, &e.last_view, sizeof(view)) && !std::memcmp(&proj, &e.last_proj, sizeof(proj)))
        return mat_identity();
    Mat4 world, unprojected;
    if (!mat_invert(view, &world) || !mat_invert(proj, &unprojected)) return mat_identity();
    return mat_mul(e.last_proj, mat_mul(mat_mul(e.last_view, world), unprojected));
}

bool camera_cut(const dai_renderer *r, const dai_scene_effects &e) {
    float moved = 0.0f;
    for (int i = 0; i < 3; ++i) moved += (r->eye[i] - e.last_eye[i]) * (r->eye[i] - e.last_eye[i]);
    return moved > CAMERA_CUT * CAMERA_CUT;
}

void shift_camera(const dai_renderer *r, dai_scene_effects *e, Mat4 *proj) {
    const uint32_t step = e->averaged ? (e->averaged - 1) % SHIFTS + 1 : 0;
    for (uint32_t axis = 0; axis < 2; ++axis) e->shift[axis] = step ? halton(step, 2 + axis) - 0.5f : 0.0f;
    vk_shift_picture(r, e->shift, proj);
}

} // namespace

void vk_shift_picture(const dai_renderer *r, const float pixels[2], Mat4 *proj) {
    const bool clipped = r->world_clip[2] > 0.0f && r->world_clip[3] > 0.0f;
    const float size[2] = { clipped ? r->world_clip[2] : (float)r->width, clipped ? r->world_clip[3] : (float)r->height };
    for (int axis = 0; axis < 2; ++axis)
        for (int c = 0; c < 4; ++c) proj->m[c * 4 + axis] += pixels[axis] * 2.0f / size[axis] * proj->m[c * 4 + 3];
}

bool vk_antialias_averages(const dai_renderer *r) {
    // A second view has its own camera, and editor lines are drawn later with
    // the same uniforms: shifted, the grid would tremble.
    return r->active.antialias == DAI_ANTIALIAS_TAA && !r->view2_active && !r->lines_count;
}

void vk_antialias_cut(dai_renderer *r) {
    if (r->scene_effects) r->scene_effects->history_valid = false;
}

bool vk_antialias_unfinished(const dai_renderer *r) {
    return r->scene_effects && r->scene_effects->history_valid && r->scene_effects->averaged + 1 < STILL_FRAMES;
}

float vk_antialias_noise(const dai_renderer *r) {
    // Only the running average repeats itself, to come to rest: a gathered picture of
    // more frames than there are patterns needs a new one in each of them.
    const uint32_t averaged = r->scene_effects ? r->scene_effects->averaged : 0;
    const uint32_t frame = averaged % NOISE_PATTERNS + r->gather.index;
    return (float)(r->noise % NOISE_PATTERNS * r->gather.count + frame);
}

extern "C" void dai_render_noise(dai_renderer *r, uint32_t number) {
    if (r) r->noise = number;
}

Mat4 vk_antialias_camera(dai_renderer *r, const Mat4 &view, Mat4 *proj) {
    dai_scene_effects *e = r->scene_effects;
    if (!e || r->side_view) return mat_identity();
    const bool goes_on = vk_antialias_averages(r) && e->history_valid && !camera_cut(r, *e);
    const Mat4 back = goes_on ? way_back(*e, view, *proj) : mat_identity();
    e->averaged = goes_on ? e->averaged + 1 : 0;
    e->history_valid = false;       // until this frame has written one
    e->last_view = view;
    e->last_proj = *proj;
    std::memcpy(e->last_eye, r->eye, sizeof(e->last_eye));
    shift_camera(r, e, proj);
    return back;
}

const Image *vk_antialias_record(dai_renderer *r, const LitPicture &lit) {
    if (r->active.antialias < DAI_ANTIALIAS_FXAA) return nullptr;
    dai_scene_effects *e = r->scene_effects;
    vk_tonemap_offscreen(r, lit, e->picture, { r->width, r->height });
    const Image &last = e->history[e->newest], &next = e->history[e->newest ^ 1];
    const bool averages = vk_antialias_averages(r);
    const EffectPass average = r->scene_pass & SCENE_RAYS ? PASS_TEMPORAL_RAYS : PASS_TEMPORAL;
    EffectRun run{ e->averaged ? average : PASS_FXAA, &next };
    run.inputs[0] = e->picture.view;
    if (averages) run.inputs[1] = vk_effects_depth(r);
    if (e->averaged) {
        run.inputs[2] = last.view;
        run.push.settings[0] = fmaxf(1.0f / (float)(e->averaged + 1), LEAST_WEIGHT);
        run.push.settings[1] = e->shift[0];
        run.push.settings[2] = e->shift[1];
        run.push.settings[3] = r->rain > 0.0f || r->particle_count ? 1.0f : 0.0f;
    } else {
        run.push.settings[0] = averages ? 1.0f : 0.0f;
    }
    vk_effect_run(r, run);
    e->newest ^= 1;
    e->history_valid = averages;
    return &next;
}
