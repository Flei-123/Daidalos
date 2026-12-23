// Edge smoothing between tone mapping and the overlays, so text and lines stay
// sharp (shaders/antialias.frag).
//
// While the camera rests, each frame is drawn shifted by a different part of a
// pixel and averaged into the history. Which frame gets which shift depends
// only on how long the camera has rested, so the same sequence of frames always
// gives the same pictures.

#include "rhi_vulkan_effects.hpp"

namespace {

// Enough samples for a clean edge; more only makes a changing light trail.
const uint32_t kHistoryFrames = 16;

float halton(uint32_t index, uint32_t base) {
    float result = 0.0f, part = 1.0f;
    for (; index; index /= base) {
        part /= (float)base;
        result += part * (float)(index % base);
    }
    return result;
}

bool accumulates(const dai_renderer *r) {
    // A second view has its own camera, and editor lines are drawn later with
    // the same uniforms: shifted, the grid would tremble.
    return r->active.antialias == DAI_ANTIALIAS_TAA && !r->view2_active && !r->lines_count;
}

} // namespace

void vk_antialias_jitter(dai_renderer *r, Mat4 *viewproj) {
    dai_scene_effects *e = r->scene_effects;
    if (!e) return;
    const bool rests = accumulates(r) && e->history_valid && !std::memcmp(&e->resting_viewproj, viewproj, sizeof(Mat4));
    e->resting_viewproj = *viewproj;
    e->resting_frames = rests ? e->resting_frames + 1 : 0;
    e->history_valid = false;       // until this frame has written one
    if (!rests) return;
    const uint32_t sample = e->resting_frames % kHistoryFrames;
    const bool clipped = r->world_clip[2] > 0.0f && r->world_clip[3] > 0.0f;
    const float w = clipped ? r->world_clip[2] : (float)r->width, h = clipped ? r->world_clip[3] : (float)r->height;
    const float dx = (halton(sample, 2) - 0.5f) * 2.0f / w, dy = (halton(sample, 3) - 0.5f) * 2.0f / h;
    for (int c = 0; c < 4; ++c) {
        viewproj->m[c * 4 + 0] += dx * viewproj->m[c * 4 + 3];
        viewproj->m[c * 4 + 1] += dy * viewproj->m[c * 4 + 3];
    }
}

const Image *vk_antialias_record(dai_renderer *r, const Image &scene) {
    if (r->active.antialias < DAI_ANTIALIAS_FXAA) return nullptr;
    dai_scene_effects *e = r->scene_effects;
    vk_tonemap_offscreen(r, scene.view, e->picture);
    const Image &last = e->history[e->newest], &next = e->history[e->newest ^ 1];
    EffectRun run{ PASS_ANTIALIAS, &next };
    run.inputs[0] = e->picture.view;
    if (e->resting_frames) {
        const uint32_t seen = e->resting_frames < kHistoryFrames ? e->resting_frames : kHistoryFrames - 1;
        run.inputs[1] = last.view;
        run.push.settings[0] = (float)seen / (float)(seen + 1);
    }
    vk_effect_run(r, run);
    e->newest ^= 1;
    e->history_valid = true;
    return &next;
}
