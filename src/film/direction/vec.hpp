// The little vector arithmetic of the camera work.
#ifndef DAI_FILM_DIRECTION_VEC_HPP
#define DAI_FILM_DIRECTION_VEC_HPP

#include "daidalos.h"

#include <cmath>

namespace daifilm {
namespace direction {

const float PI = 3.14159265f;
inline float radians(float degrees) { return degrees * PI / 180.0f; }

inline dai_vec3 operator+(dai_vec3 a, dai_vec3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline dai_vec3 operator-(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline dai_vec3 operator*(dai_vec3 a, float k) { return { a.x * k, a.y * k, a.z * k }; }
inline float dot(dai_vec3 a, dai_vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float length(dai_vec3 a) { return std::sqrt(dot(a, a)); }
inline dai_vec3 unit(dai_vec3 a) {
    const float l = length(a);
    return l > 1e-5f ? a * (1 / l) : dai_vec3{ 0, 0, 1 };
}
inline dai_vec3 cross(dai_vec3 a, dai_vec3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline dai_vec3 rotate_by(const dai_quat &q, dai_vec3 v) {
    const dai_vec3 u{ q.x, q.y, q.z }, t = cross(u, v) * 2.0f;
    return v + t * q.w + cross(u, t);
}
// Level direction at `degrees` around up: 0 is +Z, 90 is +X.
inline dai_vec3 heading(float degrees) { return { std::sin(radians(degrees)), 0, std::cos(radians(degrees)) }; }
inline float heading_of(dai_vec3 v) { return std::atan2(v.x, v.z) * 180 / PI; }
// The picture's right hand side for a camera looking along `forward`.
inline dai_vec3 right_of(dai_vec3 forward) { return unit(cross(forward, { 0, 1, 0 })); }

}  // namespace direction
}  // namespace daifilm

#endif
