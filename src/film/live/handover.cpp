#include "handover.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

float mix(float a, float b, float t) { return a + (b - a) * t; }

// Turning and pitching instead of sliding the look-at point: the view must not
// swing through the eye when the two look in opposite directions.
void angles(const daigame::Camera &c, float *yaw, float *pitch) {
    const float x = c.look.x - c.eye.x, y = c.look.y - c.eye.y, z = c.look.z - c.eye.z;
    *yaw = std::atan2(-x, -z);
    *pitch = std::atan2(y, std::hypot(x, z));
}

}  // namespace

daigame::Camera hand_over(const daigame::Camera &from, const daigame::Camera &to, double weight) {
    if (weight >= 1) return to;
    if (weight <= 0) return from;
    const float t = (float)(weight * weight * weight * (weight * (weight * 6 - 15) + 10));
    float yaw_from, pitch_from, yaw_to, pitch_to;
    angles(from, &yaw_from, &pitch_from);
    angles(to, &yaw_to, &pitch_to);
    const float yaw = yaw_from + std::remainder(yaw_to - yaw_from, 6.28318531f) * t;
    const float pitch = mix(pitch_from, pitch_to, t);
    daigame::Camera c;
    c.eye = { mix(from.eye.x, to.eye.x, t), mix(from.eye.y, to.eye.y, t), mix(from.eye.z, to.eye.z, t) };
    c.look = { c.eye.x - std::sin(yaw) * std::cos(pitch), c.eye.y + std::sin(pitch),
               c.eye.z - std::cos(yaw) * std::cos(pitch) };
    c.fov = mix(from.fov, to.fov, t);
    c.roll = mix(from.roll, to.roll, t);
    c.shift = mix(from.shift, to.shift, t);
    c.near_plane = mix(from.near_plane, to.near_plane, t);
    c.far_plane = std::fmax(from.far_plane, to.far_plane);
    return c;
}

}  // namespace daifilm
