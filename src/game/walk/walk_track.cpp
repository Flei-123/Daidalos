#include "clip_walk.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float TELEPORT = 0.5f;            // m in one tick: it was put there
const double STEP_GAP = 0.25;           // s a foot takes at least to come down again

struct Subject {
    dai_node node;
    dai_model *model;
    Stand stand;
};

uint8_t contacts_at(const dai_model *model, int clip, float seconds) {
    float speed[2];
    const uint8_t *contacts = nullptr;
    uint32_t frames = 0;
    if (!dai_model_animation_gait(model, (uint32_t)clip, speed, &contacts, &frames) || frames < 2) return 0;
    const float length = dai_model_animation_at(model, (uint32_t)clip).duration;
    if (length <= 0) return 0;
    const float t = seconds - std::floor(seconds / length) * length;
    return contacts[std::min((uint32_t)std::lround(t / length * (frames - 1)), frames - 1)];
}

// The signed way since the last tick, in model metres.
float way_of(const Subject &s, const ClipWalk &w) {
    if (!w.placed) return 0;
    float speed[2];
    const uint8_t *contacts = nullptr;
    uint32_t frames = 0;
    dai_model_animation_gait(s.model, (uint32_t)w.clip, speed, &contacts, &frames);
    const dai_vec3 ahead = daimath::rotate(s.stand.rotation, dai_vec3{ speed[0], 0, speed[1] });
    const float x = s.stand.position.x - w.last.x, z = s.stand.position.z - w.last.z, way = std::hypot(x, z);
    if (way > TELEPORT) return 0;
    const bool back = x * ahead.x + z * ahead.z < -0.3f * way * std::hypot(ahead.x, ahead.z);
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
    walk_pose(s.node, s.model, w->clip, &seconds, &mix, w->at, &stand);
    dai_model_sample(s.model, w->clip, seconds, walked.data(), (uint32_t)(walked.size() / 10));
    float landings[2];
    daifigure::closing_landings(skeleton_of(s.model), daifigure::Pose{ std::move(walked) },
                                daifigure::Pose{ std::move(stand) }, landings);
    for (int side = 0; side < 2; ++side)
        if (landings[side] > before && landings[side] <= w->walk.standing) hear(s, w, side, seconds, steps);
}

void step_node(const Subject &s, const ScenePose &pose, ClipWalk *w, float dt, std::vector<Touch> *steps) {
    const bool walks = travel_speed(s.model, pose.clip) > 0;
    if (walks && w->clip != pose.clip) *w = ClipWalk{ pose.clip };
    const float before = w->walk.standing;
    float seconds = pose.seconds;
    if (walks) {
        daifigure::walk_step(&w->walk, way_of(s, *w), dt);
        const float length = dai_model_animation_at(s.model, (uint32_t)pose.clip).duration;
        seconds = w->walk.covered / travel_speed(s.model, pose.clip);
        seconds -= length > 0 ? std::floor(seconds / length) * length : 0;
    }
    w->last = s.stand.position;
    w->at = land_seconds(0);
    const uint8_t down = contacts_at(s.model, pose.clip, seconds);
    const bool heard = w->placed && w->playing == pose.clip;
    w->playing = pose.clip;
    w->placed = true;
    if (walks && !daifigure::walk_moving(w->walk)) hear_closing(s, w, before, steps);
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
        dai_node_desc record{};
        if (dai_doc_get(g.doc, pose.first, &record) != DAI_OK || record.hidden) continue;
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
