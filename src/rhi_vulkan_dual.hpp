// shaders/include/dual_quaternion.glsl on the processor, for the shapes rays meet.
#ifndef DAI_RHI_VULKAN_DUAL_HPP
#define DAI_RHI_VULKAN_DUAL_HPP

#include "dai_vecmath.hpp"

namespace dairays {

// `m` is a column major matrix that turns and moves.
inline dai_quat quat_of(const float *m) {
    dai_quat q;
    if (m[0] + m[5] + m[10] > 0) q = { m[6] - m[9], m[8] - m[2], m[1] - m[4], 1 + m[0] + m[5] + m[10] };
    else if (m[0] > m[5] && m[0] > m[10]) q = { 1 + m[0] - m[5] - m[10], m[1] + m[4], m[8] + m[2], m[6] - m[9] };
    else if (m[5] > m[10]) q = { m[1] + m[4], 1 + m[5] - m[0] - m[10], m[6] + m[9], m[8] - m[2] };
    else q = { m[8] + m[2], m[6] + m[9], 1 + m[10] - m[0] - m[5], m[1] - m[4] };
    const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return { q.x / len, q.y / len, q.z / len, q.w / len };
}

struct DualQuat {
    dai_quat turn{ 0, 0, 0, 0 }, shift{ 0, 0, 0, 0 };

    void mix_in(const float *m, float weight) {
        const dai_quat q = quat_of(m), t = daimath::qmul({ m[12], m[13], m[14], 0 }, q);
        if (turn.x * q.x + turn.y * q.y + turn.z * q.z + turn.w * q.w < 0) weight = -weight;
        add(&turn, q, weight);
        add(&shift, t, 0.5f * weight);
    }

    dai_vec3 moved(dai_vec3 v) const {
        const float len = std::sqrt(turn.x * turn.x + turn.y * turn.y + turn.z * turn.z + turn.w * turn.w);
        if (len <= 0) return v;
        const dai_quat r{ turn.x / len, turn.y / len, turn.z / len, turn.w / len };
        const dai_vec3 axis{ r.x, r.y, r.z }, along{ shift.x / len, shift.y / len, shift.z / len };
        const dai_vec3 way = daimath::sum(daimath::difference(daimath::scaled(along, r.w), daimath::scaled(axis, shift.w / len)), daimath::cross(axis, along));
        return daimath::sum(daimath::rotate(r, v), daimath::scaled(way, 2));
    }

private:
    static void add(dai_quat *to, dai_quat q, float w) { to->x += w * q.x; to->y += w * q.y; to->z += w * q.z; to->w += w * q.w; }
};

} // namespace dairays

#endif
