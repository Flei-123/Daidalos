// Small pose arithmetic of the riding code.
#pragma once

#include "dai_vecmath.hpp"
#include "ride.hpp"

#include <cmath>

namespace dairide {

inline dai_vec3 add(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline dai_vec3 sub(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

inline bool same(const Pose &a, const Pose &b) {
    return a.position.x == b.position.x && a.position.y == b.position.y && a.position.z == b.position.z &&
           a.rotation.x == b.rotation.x && a.rotation.y == b.rotation.y && a.rotation.z == b.rotation.z &&
           a.rotation.w == b.rotation.w;
}

// The rotation that leads from one pose to the other.
inline dai_quat turn_between(const Pose &from, const Pose &to) {
    return daimath::qmul(to.rotation, daimath::conjugate(from.rotation));
}

// Where a point fixed to a floor is after the floor went from `from` to `to`.
inline dai_vec3 moved(const Pose &from, const Pose &to, dai_vec3 point) {
    return add(to.position, daimath::rotate(turn_between(from, to), sub(point, from.position)));
}

inline dai_vec3 to_floor(const Pose &floor, dai_vec3 point) {
    return daimath::rotate(daimath::conjugate(floor.rotation), sub(point, floor.position));
}

inline dai_vec3 from_floor(const Pose &floor, dai_vec3 local) {
    return add(floor.position, daimath::rotate(floor.rotation, local));
}

inline bool pose_of(dai_world *world, dai_body body, Pose *out) {
    dai_transform t{};
    if (dai_body_get(world, body, &t) != DAI_OK) return false;
    *out = { t.position, t.rotation };
    return true;
}

}  // namespace dairide
