// The vector and quaternion operations the scene layers share.
#pragma once

#include "daidalos.h"

#include <cmath>

namespace daimath {

inline dai_vec3 mul(dai_vec3 a, dai_vec3 b) { return { a.x * b.x, a.y * b.y, a.z * b.z }; }
inline dai_vec3 sum(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline dai_vec3 difference(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline dai_vec3 scaled(dai_vec3 v, float k) { return { v.x * k, v.y * k, v.z * k }; }
inline float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(dai_vec3 v) { return std::sqrt(dot(v, v)); }
inline dai_vec3 cross(dai_vec3 a, dai_vec3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline dai_vec3 unit(dai_vec3 v) {
    const float l = length(v);
    return l > 0 ? scaled(v, 1 / l) : v;
}
inline bool is_zero(dai_vec3 v) { return v.x == 0.0f && v.y == 0.0f && v.z == 0.0f; }

inline dai_vec3 rotate(dai_quat q, dai_vec3 v) {
    dai_vec3 u{ q.x, q.y, q.z };
    dai_vec3 uv{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    dai_vec3 uuv{ u.y * uv.z - u.z * uv.y, u.z * uv.x - u.x * uv.z, u.x * uv.y - u.y * uv.x };
    return { v.x + 2.0f * (q.w * uv.x + uuv.x),
             v.y + 2.0f * (q.w * uv.y + uuv.y),
             v.z + 2.0f * (q.w * uv.z + uuv.z) };
}

inline dai_quat qmul(dai_quat a, dai_quat b) {
    return { a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
             a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
             a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
             a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z };
}

inline dai_quat conjugate(dai_quat q) { return { -q.x, -q.y, -q.z, q.w }; }

}  // namespace daimath
