// The two rotations the culling needs.
#ifndef DAI_CULL_QUAT_HPP
#define DAI_CULL_QUAT_HPP

#include "daidalos.h"

namespace daicull {

inline dai_vec3 rotated(dai_quat q, dai_vec3 v) {
    const dai_vec3 t{ 2 * (q.y * v.z - q.z * v.y), 2 * (q.z * v.x - q.x * v.z), 2 * (q.x * v.y - q.y * v.x) };
    return { v.x + q.w * t.x + q.y * t.z - q.z * t.y, v.y + q.w * t.y + q.z * t.x - q.x * t.z,
             v.z + q.w * t.z + q.x * t.y - q.y * t.x };
}

inline dai_quat inverse(dai_quat q) { return { -q.x, -q.y, -q.z, q.w }; }

inline float &axis(dai_vec3 &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }
inline float axis(const dai_vec3 &v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; }

}  // namespace daicull
#endif
