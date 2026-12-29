// Quaternions beside the V3 of the modelling core.
#ifndef DAI_MOTION_MATH_HPP
#define DAI_MOTION_MATH_HPP

#include "dai_blockout.h"

#include <cmath>

namespace daimotion {

using daiblock::V3;
using daiblock::add;
using daiblock::cross;
using daiblock::dot;
using daiblock::length;
using daiblock::lerp;
using daiblock::mul;
using daiblock::normalise;
using daiblock::sub;
using daiblock::v3;

const double kPi = 3.14159265358979323846;

struct Quat {
    double x = 0, y = 0, z = 0, w = 1;
};

inline Quat operator*(const Quat &a, const Quat &b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

inline Quat conj(const Quat &q) { return { -q.x, -q.y, -q.z, q.w }; }

inline Quat normalised(const Quat &q) {
    const double n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return n > 0 ? Quat{ q.x / n, q.y / n, q.z / n, q.w / n } : Quat{};
}

inline V3 rotate(const Quat &q, V3 v) {
    const V3 u = v3(q.x, q.y, q.z);
    const V3 t = mul(cross(u, v), 2);
    return add(v, add(mul(t, q.w), cross(u, t)));
}

inline Quat axis_angle(V3 axis, double radians) {
    const V3 a = normalise(axis);
    const double s = std::sin(radians / 2);
    return { a.x * s, a.y * s, a.z * s, std::cos(radians / 2) };
}

/* The shortest turn that takes direction `from` onto `to`. */
inline Quat arc(V3 from, V3 to) {
    const V3 a = normalise(from), b = normalise(to);
    const double d = dot(a, b);
    if (d < -0.999999) {
        const V3 other = std::fabs(a.x) < 0.9 ? v3(1, 0, 0) : v3(0, 1, 0);
        return axis_angle(cross(a, other), kPi);
    }
    const V3 c = cross(a, b);
    return normalised({ c.x, c.y, c.z, 1 + d });
}

inline Quat nlerp(const Quat &a, Quat b, double t) {
    if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) b = { -b.x, -b.y, -b.z, -b.w };
    return normalised({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t });
}

/* Radians between two orientations. */
inline double angle_between(const Quat &a, const Quat &b) {
    const double d = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
    return 2 * std::acos(d > 1 ? 1 : d);
}

inline double smooth_step(double t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}

} // namespace daimotion

#endif
