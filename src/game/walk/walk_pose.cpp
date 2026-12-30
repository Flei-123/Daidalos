#include "clip_walk.hpp"
#include "lock_feet.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const float START_SECONDS = 0.25f;      // from the stand back into the walk
const float TICK_REACH = 0.05f;         // s a picture may lie off the last tick

float clip_time(dai_model *model, int clip, float covered) {
    const float length = dai_model_animation_at(model, (uint32_t)clip).duration;
    const float t = covered / travel_speed(model, clip);
    return length > 0 ? t - std::floor(t / length) * length : 0;
}

std::vector<float> rest_or_clip(dai_model *model, int clip, float seconds) {
    std::vector<float> trs((size_t)dai_model_hierarchy_count(model) * 10);
    dai_model_sample(model, clip, seconds, trs.data(), (uint32_t)(trs.size() / 10));
    return trs;
}

}  // namespace

float travel_speed(dai_model *model, int clip) {
    const ClipGait &gait = clip_gait(model, clip);
    const float speed = std::hypot(gait.speed[0], gait.speed[1]);
    return speed > 0.05f ? speed : 0;
}

int stand_clip(dai_model *model) {
    for (uint32_t i = 0; i < dai_model_animation_count(model); ++i)
        if (std::strncmp(dai_model_animation_at(model, i).name, "idle", 4) == 0 && travel_speed(model, (int)i) == 0)
            return (int)i;
    return -1;
}

bool closing(const ClipWalk &w, dai_model *model) {
    return w.clip >= 0 && w.walk.walked && !daifigure::walk_moving(w.walk) &&
           w.walk.standing < 2 * daifigure::STEP_SECONDS && stand_clip(model) >= 0;
}

bool stride_pose(const ClipWalk &w, dai_model *model, int clip, float *seconds, ClipMix *mix, double moment,
                 std::vector<float> *trs) {
    if (w.clip < 0 || w.author_paces) return false;
    const float late = std::min(std::max((float)(moment - w.at), -TICK_REACH), TICK_REACH);
    const float time = clip_time(model, w.clip, w.walk.covered + w.walk.rate * late);
    // the clip left behind is left where the walk had it
    if (mix->from == w.clip) mix->from_at = time;
    if (clip != w.clip) return false;
    *seconds = time;
    const bool moving = daifigure::walk_moving(w.walk);
    if (moving && w.walk.going >= START_SECONDS) return false;
    const int idle = stand_clip(model);
    if (idle < 0) return false;
    std::vector<float> walked;
    mixed_sample(model, clip, time, *mix, &walked);
    const float since = std::max(0.0f, w.walk.standing + (moving ? 0 : late));
    if (moving) {
        daifigure::Pose pose{ std::move(walked) };
        const float left = 1 - std::max(0.0f, w.walk.going + late) / START_SECONDS;
        daifigure::blend(&pose, daifigure::Pose{ rest_or_clip(model, idle, 0) }, left * left * (3 - 2 * left));
        *trs = std::move(pose.trs);
        return true;
    }
    // somebody who never walked has no step to finish
    const float closed = w.walk.walked ? 2 * daifigure::STEP_SECONDS : 0;
    daifigure::Pose stand{ rest_or_clip(model, idle, std::max(0.0f, since - closed)) };
    if (w.walk.walked) {
        daifigure::Pose from{ std::move(walked) };
        // the step starts from the feet as they were locked, not as the clip had them
        const ClipGait &gait = clip_gait(model, w.clip);
        if (w.stopped.size() == gait.legs.size()) move_legs(skeleton_of(model), gait.legs, w.stopped, &from);
        daifigure::closing_step(skeleton_of(model), from, since, &stand);
    }
    *trs = std::move(stand.trs);
    return true;
}

bool walk_pose(dai_node node, dai_model *model, int clip, const Stand &stand, float *seconds, ClipMix *mix,
               double moment, std::vector<float> *trs) {
    const auto found = state().run.walks.find(node);
    if (found == state().run.walks.end()) return false;
    const ClipWalk &w = found->second;
    bool posed = stride_pose(w, model, clip, seconds, mix, moment, trs);
    const ClipGait &gait = clip_gait(model, clip);
    if (gait.contacts.empty() || closing(w, model)) return posed;
    daifigure::Pose pose;
    if (posed) pose.trs = *trs;
    else mixed_sample(model, clip, *seconds, *mix, &pose.trs);
    const daifigure::Skeleton skeleton = skeleton_of(model);
    std::vector<daifigure::FootShift> shifts;
    if (!lock_offsets(w, gait, stand, skeleton, pose, &shifts)) return posed;
    move_legs(skeleton, gait.legs, shifts, &pose);
    *trs = std::move(pose.trs);
    return true;
}

}  // namespace daigame
