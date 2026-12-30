// Who stands on what, and how velocity changes between floors.
#include "pose.hpp"
#include "dai_query.h"

#include <algorithm>
#include <cmath>

namespace dairide {
namespace {

const float GAP = 0.15f;            // the floor may be this far below the feet
const float LIFT_OFF = 1.0f;        // m/s away from the surface: jumping, not standing
const float TOUCH = 0.02f;          // the feet are on it, and rub
const float STEEPEST = 0.3f;        // height of the normal of what still carries: a ray begun inside a wall hits that
const float SLICK = 1e-6f;          // friction of a figure in the air; 0 would mean the default
const float CORNER = 0.8f;          // of the half width, for things hanging over an edge

struct Candidate {
    const Body *body;
    dai_body_info info;
    Pose pose;
};

struct Support {
    bool found = false;
    uint32_t floor = 0;             // 0 = terrain
    dai_vec3 point{}, normal{ 0, 1, 0 };
};

// Half height of the turned box: a crate on its side stands lower or higher.
float height_of(const Candidate &c) {
    const dai_vec3 h = c.info.half_extent;
    const dai_quat q = c.pose.rotation;
    return std::fabs(daimath::rotate(q, { h.x, 0, 0 }).y) + std::fabs(daimath::rotate(q, { 0, h.y, 0 }).y) +
           std::fabs(daimath::rotate(q, { 0, 0, h.z }).y);
}

using Owners = std::map<dai_body, uint32_t>;

Support below(const State &state, dai_world *world, const Candidate &c, const Owners &owners) {
    const dai_body self = c.body->body;
    const dai_ray_filter filter{ &self, 1, 1 };
    const float height = height_of(c);
    const float x = c.info.half_extent.x * CORNER, z = c.info.half_extent.z * CORNER;
    const float corners[5][2] = { { 0, 0 }, { x, z }, { -x, z }, { x, -z }, { -x, -z } };
    for (const auto &at : corners) {
        const dai_vec3 from{ c.pose.position.x + at[0], c.pose.position.y, c.pose.position.z + at[1] };
        dai_ray_hit hit{};
        if (!dai_raycast_filtered(world, from, { 0, -1, 0 }, height + GAP, &filter, &hit)) continue;
        if (hit.normal.y < STEEPEST) continue;
        auto owner = owners.find(hit.body);
        uint32_t floor = owner == owners.end() ? 0 : owner->second;
        // on a loose thing: whatever that one stands on
        auto lower = state.riders.find(floor);
        if (lower != state.riders.end()) floor = lower->second.floor;
        return { true, floor, hit.point, hit.normal };
    }
    return {};
}

void change_floor(State &state, dai_world *world, const Candidate &c, const Support &support, float dt) {
    Rider &rider = state.riders[c.body->id];
    dai_vec3 linear{}, angular{};
    dai_body_get_velocity(world, c.body->body, &linear, &angular);
    const dai_vec3 foot = sub(c.pose.position, { 0, height_of(c), 0 });
    const dai_vec3 old_speed = floor_velocity(state, rider.floor, foot, dt);
    const dai_vec3 world_speed = add(linear, old_speed);
    const dai_vec3 new_speed = support.found ? floor_velocity(state, support.floor, support.point, dt)
                                             : dai_vec3{};
    const bool stands = support.found && dot(sub(world_speed, new_speed), support.normal) <= LIFT_OFF;

    dai_vec3 next = world_speed;
    if (stands) {
        next = sub(world_speed, new_speed);
        rider.momentum = {};
    } else if (rider.standing) {
        rider.momentum = old_speed;
    }
    rider.anchored = rider.anchored && stands && support.floor == rider.floor;
    rider.floor = stands ? support.floor : 0;
    rider.normal = stands ? support.normal : dai_vec3{ 0, 1, 0 };
    rider.standing = stands;
    if (!daimath::is_zero(sub(next, linear))) dai_body_set_velocity(world, c.body->body, next, angular);
}

// Feet on the floor, not just near it. On a slope the middle of a body is higher above the floor than its rim.
bool touches(const Candidate &c, const Support &support) {
    if (!support.found) return false;
    const float up = support.normal.y, width = std::fmax(c.info.half_extent.x, c.info.half_extent.z);
    const float slope = std::sqrt(std::fmax(1 - up * up, 0.0f)) / up;
    return c.pose.position.y - height_of(c) - support.point.y < TOUCH + width * slope;
}

// A figure in the air is steered into a wall every tick. With friction that pressure would hold it up there.
void rub_only_on_floors(Rider &rider, dai_world *world, dai_body body, bool on_floor) {
    const dai_body wanted = on_floor ? 0 : body;
    if (rider.slick == wanted) return;
    if (on_floor) {
        dai_body_set_surface(world, body, &rider.surface);
    } else {
        dai_body_get_surface(world, body, &rider.surface);
        dai_surface slick = rider.surface;
        slick.friction_static = slick.friction_kinetic = SLICK;
        dai_body_set_surface(world, body, &slick);
    }
    rider.slick = wanted;
}

// A floor seen for the first time has not moved yet.
void watch_floor(State &state, dai_world *world, const Body &b) {
    Pose at;
    if (state.floors.count(b.id) || !pose_of(world, b.body, &at)) return;
    state.floors[b.id] = { at, at };
}

}  // namespace

void settle(State &state, dai_world *world, const std::vector<Body> &bodies, float dt) {
    Owners owners;
    std::vector<Candidate> riders;
    for (const Body &b : bodies) {
        Candidate c{ &b, {}, {} };
        if (!dai_body_get_info(world, b.body, &c.info) || c.info.sensor) continue;
        owners[b.body] = b.id;
        if (c.info.motion != DAI_DYNAMIC) watch_floor(state, world, b);
        else if (pose_of(world, b.body, &c.pose)) riders.push_back(c);
    }
    // Lowest first, so a crate on a crate finds the floor of the lower one.
    std::sort(riders.begin(), riders.end(), [](const Candidate &a, const Candidate &b) {
        if (a.pose.position.y != b.pose.position.y) return a.pose.position.y < b.pose.position.y;
        return a.body->id < b.body->id;
    });
    for (const Candidate &c : riders) {
        const Support support = below(state, world, c, owners);
        change_floor(state, world, c, support, dt);
        Rider &rider = state.riders[c.body->id];
        if (rider.figure) rub_only_on_floors(rider, world, c.body->body, touches(c, support));
    }
}

}  // namespace dairide
