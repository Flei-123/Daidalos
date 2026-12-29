#include "inertial.hpp"

namespace daifigure {
namespace {

using daimath::conjugate;
using daimath::qmul;

struct Offset { dai_vec3 axis; float x0, v0; };

Offset translation_offset(const Switch &at, int node) {
    const dai_vec3 now = sub(at.from.position(node), at.to.position(node));
    const dai_vec3 before = sub(at.from_before.position(node), at.to_before.position(node));
    const float x0 = length(now);
    const dai_vec3 axis = unit(now);
    return { axis, x0, (x0 - dot(before, axis)) / at.step };
}

Offset rotation_offset(const Switch &at, int node) {
    dai_quat now = qmul(at.from.rotation(node), conjugate(at.to.rotation(node)));
    if (now.w < 0) now = { -now.x, -now.y, -now.z, -now.w };        // the short way round
    const dai_vec3 axis = unit({ now.x, now.y, now.z });
    const float x0 = 2 * std::atan2(length({ now.x, now.y, now.z }), now.w);
    dai_quat before = qmul(at.from_before.rotation(node), conjugate(at.to_before.rotation(node)));
    if (before.w < 0) before = { -before.x, -before.y, -before.z, -before.w };
    const float x_before = 2 * std::atan2(dot({ before.x, before.y, before.z }, axis), before.w);
    return { axis, x0, (x0 - x_before) / at.step };
}

}  // namespace

float decayed(float x0, float v0, float since, float length) {
    if (x0 < 1e-6f || length <= 0) return 0;
    v0 = std::min(v0, 0.0f);                    // moving away would overshoot
    if (v0 < 0) length = std::min(length, -5 * x0 / v0);
    if (since >= length) return 0;
    const float t1 = length, t2 = t1 * t1, t3 = t2 * t1;
    const float a0 = std::max(0.0f, (-8 * v0 * t1 - 20 * x0) / t2);
    const float a = -(a0 * t2 + 6 * v0 * t1 + 12 * x0) / (2 * t3 * t2);
    const float b = (3 * a0 * t2 + 16 * v0 * t1 + 30 * x0) / (2 * t2 * t2);
    const float c = -(3 * a0 * t2 + 12 * v0 * t1 + 20 * x0) / (2 * t3);
    const float t = std::max(since, 0.0f);
    return ((((a * t + b) * t + c) * t + a0 / 2) * t + v0) * t + x0;
}

void inertialize(const Switch &at, float since, float length, Pose *pose) {
    const int nodes = (int)pose->trs.size() / 10;
    for (int n = 0; n < nodes; ++n) {
        const Offset t = translation_offset(at, n);
        pose->set_position(n, add(pose->position(n), scaled(t.axis, decayed(t.x0, t.v0, since, length))));
        const Offset r = rotation_offset(at, n);
        const float half = decayed(r.x0, r.v0, since, length) / 2, s = std::sin(half);
        pose->set_rotation(n, qmul({ r.axis.x * s, r.axis.y * s, r.axis.z * s, std::cos(half) }, pose->rotation(n)));
    }
}

}  // namespace daifigure
