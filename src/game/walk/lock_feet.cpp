#include "lock_feet.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

// Of the leg length.
const float WALK_LIMIT = 0.3f;      // a walking foot left this far behind is let go; a 2 m curve takes 0.25
const float STAND_LIMIT = 0.12f;    // a standing figure that turns steps round sooner
const float STEP_LIFT = 0.08f;
const float SLOPE_SECONDS = 0.1f;   // the slope is read smoothed
const float STEEPEST = 0.6f;        // m per m: more is a jump or a ledge, not a floor

dai_vec3 to_world(const Stand &stand, dai_vec3 p) {
    return daifigure::add(stand.position, daimath::rotate(stand.rotation, daimath::scaled(p, stand.scale)));
}

dai_vec3 to_model(const Stand &stand, dai_vec3 offset) {
    return daimath::scaled(daimath::rotate(daimath::conjugate(stand.rotation), offset), 1 / stand.scale);
}

float heading_of(const Stand &stand) {
    const dai_vec3 ahead = daimath::rotate(stand.rotation, dai_vec3{ 0, 0, 1 });
    return std::atan2(ahead.x, ahead.z);
}

daifigure::SolePoints world_sole(const Stand &stand, const daifigure::SolePoints &p) {
    return { { to_world(stand, p.at[0]), to_world(stand, p.at[1]) } };
}

bool other_stepping(const ClipWalk &w, size_t leg) {
    for (size_t i = 0; i < MOST_LEGS; ++i)
        if (i != leg && daifigure::foot_stepping(w.locks[i])) return true;
    return false;
}

bool out_of_reach(const daifigure::Skeleton &s, const daifigure::Pose &pose, const ModelLeg &leg, dai_vec3 offset) {
    const dai_vec3 hip = daifigure::placed(s, pose, leg.root).position;
    const dai_vec3 end = daifigure::add(daifigure::placed(s, pose, leg.end).position, offset);
    return daifigure::length(daifigure::sub(end, hip)) > (0.999f + MOST_HIP_DROP) * leg.length;
}

// How far the floor under a world point lies above the node's.
float floor_under(const ClipWalk &w, const Stand &stand, dai_vec3 p) {
    return w.rise_x * (p.x - stand.position.x) + w.rise_z * (p.z - stand.position.z);
}

}  // namespace

void follow_slope(ClipWalk *w, dai_vec3 moved, float dt) {
    const float way = std::hypot(moved.x, moved.z);
    if (way < 1e-4f) return;            // standing: it stays on the slope it came to
    const float climb = std::max(-STEEPEST, std::min(moved.y / way, STEEPEST));
    const float share = std::min(1.0f, dt / SLOPE_SECONDS);
    w->rise_x += (climb * moved.x / way - w->rise_x) * share;
    w->rise_z += (climb * moved.z / way - w->rise_z) * share;
}

void release_locks(ClipWalk *w) {
    for (daifigure::FootLock &lock : w->locks) lock = daifigure::FootLock();
}

void feed_locks(ClipWalk *w, const LockFrame &f, const std::vector<float> &trs, dai_model *model, dai_vec3 moved,
                bool carried, float dt) {
    const daifigure::Skeleton skeleton = skeleton_of(model);
    const daifigure::Pose pose{ trs };
    const std::vector<uint8_t> &mask = f.gait.contacts;
    const uint8_t down = mask[std::min((size_t)std::lround(f.clip_share * (mask.size() - 1)), mask.size() - 1)];
    for (size_t i = 0; i < f.gait.legs.size() && i < MOST_LEGS; ++i) {
        const ModelLeg &leg = f.gait.legs[i];
        const float size = leg.length * f.stand.scale;
        const daifigure::SolePoints sole = sole_points(skeleton, pose, leg);
        daifigure::FootTick tick;
        tick.sole = world_sole(f.stand, sole);
        tick.point = daifigure::support_point(f.gait.floors[i], sole);
        tick.planted = (down >> i) & 1;
        tick.carried = carried;
        tick.moved = moved;
        tick.node_heading = heading_of(f.stand);
        tick.limit = (carried ? STAND_LIMIT : WALK_LIMIT) * size;
        tick.beyond = w->locks[i].held &&
                      out_of_reach(skeleton, pose, leg, to_model(f.stand, daifigure::foot_shift(
                          w->locks[i], tick.sole, tick.node_heading).offset));
        tick.may_step = !other_stepping(*w, i);
        tick.lift = STEP_LIFT * size;
        tick.dt = dt;
        if (!tick.planted && f.pace != 0) tick.air = daifigure::share_until_planted(mask, i, f.clip_share, f.pace) / std::fabs(f.pace);
        daifigure::hold_foot(&w->locks[i], tick);
    }
}

bool lock_offsets(const ClipWalk &w, const ClipGait &gait, const Stand &stand, const daifigure::Skeleton &skeleton,
                  const daifigure::Pose &pose, std::vector<daifigure::FootShift> *out) {
    bool any = false;
    out->assign(gait.legs.size(), { { 0, 0, 0 }, 0 });
    for (size_t i = 0; i < gait.legs.size() && i < MOST_LEGS; ++i) {
        const daifigure::SolePoints sole = world_sole(stand, sole_points(skeleton, pose, gait.legs[i]));
        daifigure::FootShift shift = daifigure::foot_shift(w.locks[i], sole, heading_of(stand));
        shift.offset.y += floor_under(w, stand, sole.at[0]);
        shift.offset = to_model(stand, shift.offset);
        (*out)[i] = shift;
        any = any || daifigure::length(shift.offset) > 1e-4f || std::fabs(shift.turn) > 1e-4f;
    }
    return any;
}

}  // namespace daigame
