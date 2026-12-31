#include "pose.hpp"
#include "dai_query.h"

namespace dairide {
namespace {

// Farther than this in one call is a teleport (a floor put away, a lift reset):
// riders stay.
const float TELEPORT = 2.0f;    // metres
const float CREEP = 0.005f;     // metres per tick: less than walking, more than friction lets slip
const uint32_t UPRIGHT = DAI_FREEZE_ROT_X | DAI_FREEZE_ROT_Z;

struct Motion {
    Pose from, to;
};

// The part of a rotation about the vertical: what is left of it without tipping.
dai_quat heading_of(dai_quat q) {
    const float length = std::sqrt(q.y * q.y + q.w * q.w);
    return length > 0 ? dai_quat{ 0, q.y / length, 0, q.w / length } : dai_quat{ 0, 0, 0, 1 };
}

// Gravity on a slope moves a standing figure a little every tick before friction
// holds it. Below CREEP along the surface it is put back, anything faster is its
// own movement. Across the surface the contact solver stays in charge.
dai_vec3 hold_in_place(Rider &rider, const Pose &floor, dai_vec3 contact) {
    const dai_vec3 slip = sub(contact, from_floor(floor, rider.anchor));
    const float depth = dot(slip, rider.normal);
    const dai_vec3 along = sub(slip, { rider.normal.x * depth, rider.normal.y * depth, rider.normal.z * depth });
    if (rider.anchored && dot(along, along) < CREEP * CREEP) return sub(contact, along);
    rider.anchor = to_floor(floor, contact);
    rider.anchored = true;
    return contact;
}

// A figure (steered, or frozen upright) is carried by the point it touches the
// floor with and only turns about the vertical, so a rocking deck neither tilts
// nor shifts it.
void carry_upright(Rider &rider, dai_world *world, dai_body body, const Motion &floor, const dai_body_info &info) {
    Pose at;
    if (!pose_of(world, body, &at)) return;
    const float radius = info.round_radius;
    // to the middle of the round underside; a flat one touches right below
    const dai_vec3 lift{ 0, info.half_extent.y - radius, 0 };
    const dai_vec3 reach{ rider.normal.x * radius, rider.normal.y * radius, rider.normal.z * radius };
    const dai_vec3 contact = hold_in_place(rider, floor.from, sub(sub(at.position, lift), reach));
    const dai_quat full = turn_between(floor.from, floor.to);
    const float yaw = 2.0f * std::atan2(full.y, full.w);
    const dai_quat flat{ 0, std::sin(yaw * 0.5f), 0, std::cos(yaw * 0.5f) };
    rider.normal = daimath::rotate(full, rider.normal);
    const dai_vec3 next{ rider.normal.x * radius, rider.normal.y * radius, rider.normal.z * radius };
    // Friction on a tilting floor would slowly roll a figure over.
    dai_body_set_transform(world, body, add(add(moved(floor.from, floor.to, contact), next), lift),
                           daimath::qmul(flat, heading_of(at.rotation)));
    dai_vec3 linear{}, angular{};
    dai_body_get_velocity(world, body, &linear, &angular);
    dai_body_set_velocity(world, body, daimath::rotate(flat, linear), { 0, angular.y, 0 });
    if (yaw != 0.0f) rider.turn = std::remainder(rider.turn + yaw, 6.28318531f);
}

// A loose thing is rigidly part of the floor for this move.
void carry_loose(dai_world *world, dai_body body, const Motion &floor) {
    Pose at;
    if (!pose_of(world, body, &at)) return;
    const dai_quat turn = turn_between(floor.from, floor.to);
    dai_body_set_transform(world, body, moved(floor.from, floor.to, at.position),
                           daimath::qmul(turn, at.rotation));
    if (same({ {}, floor.from.rotation }, { {}, floor.to.rotation })) return;
    dai_vec3 linear{}, angular{};
    dai_body_get_velocity(world, body, &linear, &angular);
    dai_body_set_velocity(world, body, daimath::rotate(turn, linear), daimath::rotate(turn, angular));
}

// The floors that moved since the last call.
std::map<uint32_t, Motion> floor_motions(State &state, dai_world *world, const std::vector<Body> &bodies) {
    std::map<uint32_t, Motion> out;
    for (const Body &b : bodies) {
        auto it = state.floors.find(b.id);
        Pose now;
        if (it == state.floors.end() || !pose_of(world, b.body, &now)) continue;
        if (!same(it->second.seen, now)) out[b.id] = { it->second.seen, now };
        it->second.seen = now;
    }
    return out;
}

}  // namespace

void begin_tick(State &state) {
    for (auto &kv : state.floors) kv.second.start = kv.second.seen;
}

void carry(State &state, dai_world *world, const std::vector<Body> &bodies) {
    const std::map<uint32_t, Motion> motions = floor_motions(state, world, bodies);
    if (motions.empty()) return;
    for (const Body &b : bodies) {
        auto rider = state.riders.find(b.id);
        if (rider == state.riders.end()) continue;
        auto floor = motions.find(rider->second.floor);
        dai_body_info info{};
        Pose at;
        if (floor == motions.end() || !dai_body_get_info(world, b.body, &info) ||
            !pose_of(world, b.body, &at)) continue;
        const dai_vec3 step = sub(moved(floor->second.from, floor->second.to, at.position), at.position);
        if (dot(step, step) > TELEPORT * TELEPORT) continue;
        if (rider->second.figure || (info.frozen & UPRIGHT) == UPRIGHT)
            carry_upright(rider->second, world, b.body, floor->second, info);
        else
            carry_loose(world, b.body, floor->second);
    }
}

dai_vec3 floor_velocity(const State &state, uint32_t floor, dai_vec3 at, float dt) {
    auto it = state.floors.find(floor);
    // A floor at rest has to say exactly zero: what rounding leaves would wake whatever stands on it, every tick.
    if (it == state.floors.end() || dt <= 0 || same(it->second.seen, it->second.start)) return {};
    const dai_vec3 step = sub(at, moved(it->second.seen, it->second.start, at));
    if (dot(step, step) > TELEPORT * TELEPORT) return {};
    return { step.x / dt, step.y / dt, step.z / dt };
}

}  // namespace dairide
