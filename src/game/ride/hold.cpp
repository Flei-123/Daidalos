#include "pose.hpp"
#include "dai_query.h"

namespace dairide {
namespace {

bool carries_someone(const State &state, uint32_t floor) {
    for (const auto &kv : state.riders)
        if (kv.second.floor == floor) return true;
    return false;
}

dai_quat spun(dai_quat q, dai_vec3 angular, float dt) {
    const float speed = std::sqrt(dot(angular, angular));
    if (speed == 0.0f) return q;
    const float half = speed * dt * 0.5f, s = std::sin(half) / speed;
    return daimath::qmul({ angular.x * s, angular.y * s, angular.z * s, std::cos(half) }, q);
}

}  // namespace

void hold_floors(State &state, dai_world *world, const std::vector<Body> &bodies) {
    state.held.clear();
    for (const Body &b : bodies) {
        dai_body_info info{};
        if (!dai_body_get_info(world, b.body, &info) || info.motion != DAI_KINEMATIC ||
            !carries_someone(state, b.id)) continue;
        Held held{ b.body, {}, {} };
        dai_body_get_velocity(world, b.body, &held.linear, &held.angular);
        if (daimath::is_zero(held.linear) && daimath::is_zero(held.angular)) continue;
        dai_body_set_velocity(world, b.body, {}, {});
        state.held.push_back(held);
    }
}

void release_floors(State &state, dai_world *world, float dt) {
    for (const Held &h : state.held) {
        Pose at;
        if (!pose_of(world, h.body, &at)) continue;
        dai_body_set_transform(world, h.body,
                               add(at.position, { h.linear.x * dt, h.linear.y * dt, h.linear.z * dt }),
                               spun(at.rotation, h.angular, dt));
        dai_body_set_velocity(world, h.body, h.linear, h.angular);
    }
    state.held.clear();
}

void before_step(State &state, dai_world *world, const std::vector<Body> &bodies) {
    for (const Body &b : bodies) {
        const auto rider = state.riders.find(b.id);
        Pose at;
        if (rider != state.riders.end() && rider->second.figure && pose_of(world, b.body, &at))
            rider->second.before = at.position;
    }
}

void after_step(State &state, dai_world *world, const std::vector<Body> &bodies) {
    for (const Body &b : bodies) {
        const auto rider = state.riders.find(b.id);
        Pose at;
        if (rider != state.riders.end() && rider->second.figure && pose_of(world, b.body, &at))
            rider->second.moved = sub(at.position, rider->second.before);
    }
}

}  // namespace dairide
