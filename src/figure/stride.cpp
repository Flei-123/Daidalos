#include "stride.hpp"

#include <algorithm>

namespace daifigure {
namespace {

const float MOVING = 0.05f;             // m/s below which a figure stands
const float LIFT = 0.07f;               // m a closing foot comes off the ground
const float NEAR_ENOUGH = 0.04f;        // m a foot may be off without a step
const float PELVIS_DROP = 0.3f;
const float RESTED = 0.2f;              // s

float smooth(float t) {
    t = std::min(std::max(t, 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}

dai_quat between(dai_quat a, dai_quat b, float share) {
    const float side = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -1.0f : 1.0f;
    dai_quat q{ a.x + (b.x * side - a.x) * share, a.y + (b.y * side - a.y) * share,
                a.z + (b.z * side - a.z) * share, a.w + (b.w * side - a.w) * share };
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x / l, q.y / l, q.z / l, q.w / l };
}

float over_ground(dai_vec3 a, dai_vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

// The foot further from its place goes first; `turn[side]` is its place in line, -1 = stays.
void order_of(const float off[2], int turn[2]) {
    const int first = off[0] >= off[1] ? 0 : 1, other = 1 - first;
    turn[first] = off[first] > NEAR_ENOUGH ? 0 : -1;
    turn[other] = off[other] > NEAR_ENOUGH ? (turn[first] < 0 ? 0 : 1) : -1;
}

void places(const Skeleton &s, const Pose &pose, const Leg legs[2], Placed out[2]) {
    for (int side = 0; side < 2; ++side) out[side] = placed(s, pose, legs[side].ankle);
}

void turn_ankle(const Skeleton &s, Pose *pose, int ankle, dai_quat wanted) {
    const dai_quat parent = placed(s, *pose, s.parents[(size_t)ankle]).rotation;
    pose->set_rotation(ankle, daimath::qmul(daimath::conjugate(parent), wanted));
}

}  // namespace

void walk_step(Walk *walk, float along, float dt) {
    if (dt <= 0) return;
    walk->rate = along / dt;
    if (std::fabs(walk->rate) > MOVING) {
        // only a figure that had come to rest blends into its walk
        if (walk_moving(*walk)) walk->going += dt;
        else walk->going = walk->standing > RESTED ? 0 : 10;
        walk->standing = 0;
        walk->walked = true;
        walk->covered += along;
    } else {
        walk->rate = 0;
        walk->standing += dt;
    }
}

bool walk_moving(const Walk &walk) { return walk.walked && walk.standing == 0; }

bool legs_of(const Skeleton &s, Leg legs[2]) {
    for (int side = 0; side < 2; ++side) {
        const std::string tail = side ? "_r" : "_l";
        legs[side] = { s.find("thigh" + tail), s.find("knee" + tail), s.find("ankle" + tail) };
        if (legs[side].thigh < 0 || legs[side].knee < 0 || legs[side].ankle < 0) return false;
    }
    return true;
}

void blend(Pose *pose, const Pose &other, float share) {
    if (pose->trs.size() != other.trs.size()) return;
    for (int node = 0; node < (int)(pose->trs.size() / 10); ++node) {
        const dai_vec3 from = pose->position(node);
        pose->set_position(node, add(from, scaled(sub(other.position(node), from), share)));
        pose->set_rotation(node, between(pose->rotation(node), other.rotation(node), share));
    }
}

void closing_landings(const Skeleton &s, const Pose &walked, const Pose &stand, float out[2]) {
    out[0] = out[1] = -1;
    Leg legs[2];
    if (!legs_of(s, legs)) return;
    Placed from[2], to[2];
    places(s, walked, legs, from);
    places(s, stand, legs, to);
    const float off[2] = { over_ground(from[0].position, to[0].position), over_ground(from[1].position, to[1].position) };
    int turn[2];
    order_of(off, turn);
    for (int side = 0; side < 2; ++side)
        if (turn[side] >= 0) out[side] = STEP_SECONDS * (turn[side] + 1);
}

void closing_step(const Skeleton &s, const Pose &walked, float since, Pose *stand) {
    Leg legs[2];
    if (since >= 2 * STEP_SECONDS || !legs_of(s, legs)) return;
    Placed from[2], to[2];
    places(s, walked, legs, from);
    places(s, *stand, legs, to);
    float landings[2];
    closing_landings(s, walked, *stand, landings);
    Pose body = walked;
    blend(&body, *stand, smooth(since / (2 * STEP_SECONDS)));
    std::vector<Reach> reaches;
    std::vector<dai_quat> ankles;
    for (int side = 0; side < 2; ++side) {
        // a foot that need not move settles the few centimetres with the body
        const float u = landings[side] < 0 ? smooth(since / (2 * STEP_SECONDS))
                                           : std::min(std::max((since - landings[side]) / STEP_SECONDS + 1, 0.0f), 1.0f);
        const float way = smooth(u);
        dai_vec3 target = add(from[side].position, scaled(sub(to[side].position, from[side].position), way));
        if (landings[side] >= 0) target.y += LIFT * std::sin(3.14159265f * u);
        reaches.push_back({ legs[side].thigh, legs[side].knee, legs[side].ankle, target });
        ankles.push_back(between(from[side].rotation, to[side].rotation, way));
    }
    settle(s, &body, reaches, PELVIS_DROP);
    for (size_t i = 0; i < reaches.size(); ++i) {
        const Reach &r = reaches[i];
        const dai_vec3 a = placed(s, body, r.root).position, b = placed(s, body, r.mid).position,
                       c = placed(s, body, r.end).position;
        dai_vec3 bend = sub(b, scaled(add(a, c), 0.5f));
        if (length(bend) < 0.02f) bend = { 0, 0, 1 };
        reach(s, &body, r.root, r.mid, r.end, r.target, bend);
        turn_ankle(s, &body, r.end, ankles[i]);
    }
    *stand = std::move(body);
}

}  // namespace daifigure
