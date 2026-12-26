#include "playtest_steer.hpp"

#include <cmath>

namespace daiagent {
namespace {

const double TURN_STEP = 0.12;          // radians per tick a hand turns the view
const float AIM_SLACK = 0.06f;          // radians a flyer may be off before it turns
// A walk key counts when the way leans this much towards it: eight directions.
const float LEAN = 0.38f;
const int REPLAN_TICKS = 15;
const float NEAR_WAYPOINT = 0.3f;
const float STEP_UP = 0.12f;            // higher than this needs a hop, as in kit.goTo
const float HOP_DISTANCE = 0.9f;

float turn_to(dai_quat q, float x, float z) {
    const float fx = -2 * (q.x * q.z + q.w * q.y), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));
    return std::remainder(std::atan2(-x, -z) - std::atan2(-fx, -fz), 6.28318531f);
}

}  // namespace

float ground_distance(dai_vec3 a, dai_vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

Keys walk_keys(dai_vec3 from, dai_vec3 to, double facing) {
    const float x = to.x - from.x, z = to.z - from.z, length = std::hypot(x, z);
    Keys keys;
    if (length < 1e-4f) return keys;
    const float c = (float)std::cos(facing), s = (float)std::sin(facing);
    const float right = (x * c - z * s) / length, back = (x * s + z * c) / length;
    if (right > LEAN) keys.insert("d");
    if (right < -LEAN) keys.insert("a");
    if (back > LEAN) keys.insert("s");
    if (back < -LEAN) keys.insert("w");
    return keys;
}

Keys fly_keys(dai_vec3 from, dai_quat q, dai_vec3 to) {
    const float fy = -2 * (q.y * q.z - q.w * q.x);
    const float x = to.x - from.x, y = to.y - from.y, z = to.z - from.z;
    const float turn = turn_to(q, x, z);
    const float climb = std::atan2(y, std::hypot(x, z)) - std::asin(std::fmax(-1.0f, std::fmin(1.0f, fy)));
    Keys keys;
    if (turn > AIM_SLACK) keys.insert("a");
    if (turn < -AIM_SLACK) keys.insert("d");
    if (climb > AIM_SLACK) keys.insert("w");
    if (climb < -AIM_SLACK) keys.insert("s");
    return keys;
}

float look_towards(dai_vec3 eyes, dai_vec3 to, const daigame::Goal &goal, Hands *hands) {
    const float x = to.x - eyes.x, y = to.y - eyes.y, z = to.z - eyes.z;
    const double yaw = std::remainder(std::atan2(-x, -z) - goal.facing, 6.283185307);
    const double pitch = std::atan2(y, std::hypot(x, z)) - goal.pitch;
    if (goal.turn > 0) {
        const auto pixels = [&](double angle) { return -std::fmax(-TURN_STEP, std::fmin(TURN_STEP, angle)) / goal.turn; };
        hands->mouse_x = pixels(yaw);
        hands->mouse_y = pixels(pitch);
    }
    return (float)std::hypot(yaw, pitch);
}

float off_heading(dai_vec3 from, dai_quat rotation, dai_vec3 to) {
    return std::fabs(turn_to(rotation, to.x - from.x, to.z - from.z));
}

Keys Walker::towards(dai_vec3 from, dai_vec3 to, double facing) {
    if (age_-- <= 0 || ground_distance(goal_, to) > 0.5f) {
        age_ = REPLAN_TICKS;
        goal_ = to;
        next_ = 0;
        daigame::find_path(from, to, &points_);
    }
    while (next_ + 1 < points_.size() && ground_distance(from, points_[next_]) < NEAR_WAYPOINT) ++next_;
    const dai_vec3 waypoint = points_.empty() ? to : points_[next_];
    Keys keys = walk_keys(from, waypoint, facing);
    dai_vec3 floor{};
    if (ground_distance(from, waypoint) < HOP_DISTANCE && dai_nav_nearest(daigame::navigation(), from, &floor) &&
        waypoint.y - floor.y > STEP_UP)
        keys.insert("space");
    return keys;
}

}  // namespace daiagent
