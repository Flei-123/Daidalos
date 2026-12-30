// The few vector and quaternion helpers the body code adds to dai_vecmath.
#pragma once

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

namespace daifigure {

inline dai_vec3 add(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline dai_vec3 sub(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline dai_vec3 scaled(dai_vec3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline dai_vec3 cross(dai_vec3 a, dai_vec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline float length(dai_vec3 a) { return std::sqrt(dot(a, a)); }
inline dai_vec3 unit(dai_vec3 a, dai_vec3 otherwise = { 0, 0, 1 }) {
    const float l = length(a);
    return l > 1e-6f ? scaled(a, 1 / l) : otherwise;
}

inline dai_quat normalised(dai_quat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x / l, q.y / l, q.z / l, q.w / l };
}

inline dai_quat axis_angle(dai_vec3 axis, float angle) {
    const dai_vec3 v = scaled(unit(axis), std::sin(angle / 2));
    return { v.x, v.y, v.z, std::cos(angle / 2) };
}

// The shortest rotation that turns direction a into direction b.
inline dai_quat turn_from_to(dai_vec3 a, dai_vec3 b) {
    a = unit(a);
    b = unit(b);
    const float d = dot(a, b);
    if (d < -0.9999f) {                                 // opposite: any axis across will do
        const dai_vec3 axis = unit(cross(std::fabs(a.x) < 0.9f ? dai_vec3{ 1, 0, 0 } : dai_vec3{ 0, 1, 0 }, a));
        return { axis.x, axis.y, axis.z, 0 };
    }
    const dai_vec3 c = cross(a, b);
    const float w = 1 + d, l = std::sqrt(dot(c, c) + w * w);
    return { c.x / l, c.y / l, c.z / l, w / l };
}

}  // namespace daifigure
