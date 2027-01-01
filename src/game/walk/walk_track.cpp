#include "clip_walk.hpp"
#include "lock_feet.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float TELEPORT = 0.5f;            // m in one tick: it was put there
const float CREEP = 0.05f;              // m/s below which a node stands
const double STEP_GAP = 0.25;           // s a foot takes at least to come down again

struct Subject {
    dai_node node;
    dai_model *model;
    Stand stand;
};

uint8_t down_at(const dai_model *model, const ClipWalk &w, float seconds) {
    if (w.feet.empty()) return 0;
    const float length = dai_model_animation_at(model, (uint32_t)w.playing).duration;
    if (length <= 0) return 0;
    const float t = seconds - std::floor(seconds / length) * length;
    return w.feet[std::min((size_t)std::lround(t / length * (w.feet.size() - 1)), w.feet.size() - 1)];
}

// The signed way since the last tick, in model units.
float way_of(const Subject &s, const ClipWalk &w, dai_vec3 moved) {
    const ClipGait &gait = clip_gait(s.model, w.clip);
    const dai_vec3 ahead = daimath::rotate(s.stand.rotation, dai_vec3{ gait.speed[0], 0, gait.speed[1] });
    const float way = std::hypot(moved.x, moved.z);
    const bool back = moved.x * ahead.x + moved.z * ahead.z < -0.3f * way * std::hypot(ahead.x, ahead.z);
    return (back ? -way : way) / s.stand.scale;
}

void hear(const Subject &s, ClipWalk *w, int side, float seconds, std::vector<Touch> *steps) {
    if (land_seconds(0) - w->landed[side] < STEP_GAP) return;
    w->landed[side] = land_seconds(0);
    std::vector<float> trs((size_t)dai_model_hierarchy_count(s.model) * 10);
    dai_model_sample(s.model, w->playing, seconds, trs.data(), (uint32_t)(trs.size() / 10));
    const daifigure::Skeleton skeleton = skeleton_of(s.model);
    const int ankle = skeleton.find(side ? "ankle_r" : "ankle_l");
    if (ankle < 0) return;
    const dai_vec3 at = daifigure::placed(skeleton, daifigure::Pose{ std::move(trs) }, ankle).position;
    const dai_vec3 turned = daimath::rotate(s.stand.rotation, daimath::scaled(at, s.stand.scale));
    steps->push_back(step_touch(s.node, { s.stand.position.x + turned.x, s.stand.position.y, s.stand.position.z + turned.z }));
}

// The feet of the closing step come down at times of their own.
void hear_closing(const Subject &s, ClipWalk *w, float before, std::vector<Touch> *steps) {
    if (!w->walk.walked || before >= 3 * daifigure::STEP_SECONDS) return;
    float seconds = 0;
    ClipMix mix;
    std::vector<float> walked((size_t)dai_model_hierarchy_count(s.model) * 10), stand = walked;
    stride_pose(*w, s.model, w->clip, &seconds, &mix, w->at, &stand);
    dai_model_sample(s.model, w->clip, seconds, walked.data(), (uint32_t)(walked.size() / 10));
    float landings[2];
    daifigure::closing_landings(skeleton_of(s.model), daifigure::Pose{ std::move(walked) },
                                daifigure::Pose{ std::move(stand) }, landings);
    for (int side = 0; side < 2; ++side)
        if (landings[side] > before && landings[side] <= w->walk.standing) hear(s, w, side, seconds, steps);
}

// Planted feet hold while a walk drives the figure, or while it stands: a node that slides
// about in a clip made to stand (pushed, carried, swimming) keeps its clip.
void lock_node(const Subject &s, const ScenePose &pose, ClipWalk *w, dai_vec3 moved, float seconds, float dt) {
    const bool travels = travel_speed(s.model, pose.clip) > 0;
    const bool walking = travels && daifigure::walk_moving(w->walk);
    const bool standing = std::hypot(moved.x, moved.z) < CREEP * dt;
    // a walk that does not move is shown as the stand (stride_pose), unless its author paces it
    const int idle = travels && !walking && !w->author_paces ? stand_clip(s.model) : -1;
    const ClipGait &gait = clip_gait(s.model, idle >= 0 ? idle : pose.clip);
    if (gait.contacts.empty() || (travels && w->author_paces) || closing(*w, s.model) || !(walking || standing)) {
        release_locks(w);
        return;
    }
    ClipMix mix = pose.mix;
    float at = seconds;
    std::vector<float> trs;
    if (!stride_pose(*w, s.model, pose.clip, &at, &mix, w->at, &trs)) mixed_sample(s.model, pose.clip, at, mix, &trs);
    const float length = dai_model_animation_at(s.model, (uint32_t)pose.clip).duration;
    const float share = length > 0 ? at / length - std::floor(at / length) : 0;
    // a walk runs at the pace of the way gone, everything else at its own
    const float seconds_per_second = walking ? w->walk.rate / travel_speed(s.model, pose.clip) : 1.0f;
    const float pace = length > 0 ? seconds_per_second / length : 0;
    feed_locks(w, { gait, s.stand, share, pace }, trs, s.model, moved, !walking, dt);
    if (!walking) return;
    const daifigure::Pose unlocked{ std::move(trs) };
    lock_offsets(*w, gait, s.stand, skeleton_of(s.model), unlocked, &w->stopped);
}

void step_node(const Subject &s, const ScenePose &pose, ClipWalk *w, float dt, std::vector<Touch> *steps) {
    const bool walks = travel_speed(s.model, pose.clip) > 0;
    if (walks && w->clip != pose.clip) {
        w->clip = pose.clip;
        w->walk = daifigure::Walk();
        w->placed = false;
    }
    dai_vec3 moved = w->placed ? daifigure::sub(s.stand.position, w->last) : dai_vec3{ 0, 0, 0 };
    if (std::hypot(moved.x, moved.z) > TELEPORT) {
        moved = { 0, 0, 0 };
        release_locks(w);
    }
    const float before = w->walk.standing;
    float seconds = pose.seconds;
    follow_slope(w, moved, dt);
    w->last = s.stand.position;
    w->at = land_seconds(0);
    if (walks) {
        daifigure::walk_step(&w->walk, way_of(s, *w, moved), dt);
        const float length = dai_model_animation_at(s.model, (uint32_t)pose.clip).duration;
        w->author_paces = pose.paced && !w->walk.walked;
        if (!w->author_paces) {
            seconds = w->walk.covered / travel_speed(s.model, pose.clip);
            seconds -= length > 0 ? std::floor(seconds / length) * length : 0;
        }
    }
    const bool heard = w->placed && w->playing == pose.clip;
    if (w->playing != pose.clip) w->feet = clip_gait(s.model, pose.clip).contacts;
    w->playing = pose.clip;
    w->placed = true;
    lock_node(s, pose, w, moved, seconds, dt);
    const uint8_t down = down_at(s.model, *w, seconds);
    if (walks && !w->author_paces && !daifigure::walk_moving(w->walk)) hear_closing(s, w, before, steps);
    else if (heard)
        for (int side = 0; side < 2; ++side)
            if (down & ~w->down & (1 << side)) hear(s, w, side, seconds, steps);
    w->down = down;
}

}  // namespace

void update_walks(double dt) {
    State &g = state();
    std::vector<Touch> steps;
    for (const auto &pose : g.poses) {
        // an author's own clip time wins, and kit.figure places its own feet
        if (pose.second.clip < 0 || pose.second.timed || g.run.figures.count(pose.first)) {
            g.run.walks.erase(pose.first);
            continue;
        }
        const dai_node_desc *record = dai_doc_peek(g.doc, pose.first);
        if (!record || record->hidden) continue;
        Subject s{ pose.first, node_model(pose.first), {} };
        if (!s.model) continue;
        dai_vec3 scale{ 1, 1, 1 };
        dai_doc_world_transform(g.doc, pose.first, &s.stand.position, &s.stand.rotation, &scale);
        live_transform(pose.first, &s.stand.position, &s.stand.rotation);
        s.stand.scale = scale.x > 0 ? scale.x : 1;
        step_node(s, pose.second, &g.run.walks[pose.first], (float)dt, &steps);
    }
    sound_touches(steps);
}

}  // namespace daigame
