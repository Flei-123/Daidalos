// A turn and a step, and the smooth mix of several (dual quaternions): a limb that is
// turned half by one bone and half by the next keeps its thickness.
#ifndef DAI_HUMAN_MOTION_HPP
#define DAI_HUMAN_MOTION_HPP

#include "../modelling/mesh.hpp"

#include <cmath>

namespace daihuman {

using daimodel::V3;

struct Quat { double x = 0, y = 0, z = 0, w = 1; };

inline Quat operator*(Quat a, Quat b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

inline V3 turn(Quat q, V3 p) {
    using namespace daimodel;
    const V3 u = v3(q.x, q.y, q.z), t = mul(cross(u, p), 2);
    return add(add(p, mul(t, q.w)), cross(u, t));
}

inline Quat about(V3 axis, double radians) {
    const V3 n = daimodel::normalise(axis);
    const double s = std::sin(radians / 2);
    return { n.x * s, n.y * s, n.z * s, std::cos(radians / 2) };
}

/* The shortest turn that brings one direction to the other. */
inline Quat between(V3 from, V3 to) {
    using namespace daimodel;
    const V3 a = normalise(from), b = normalise(to), axis = cross(a, b);
    const double angle = std::atan2(length(axis), dot(a, b));
    return length(axis) < 1e-9 ? Quat{} : about(axis, angle);
}

/* The first `share` of a turn. */
inline Quat part_of(Quat q, double share) {
    if (q.w < 0) q = { -q.x, -q.y, -q.z, -q.w };
    const V3 axis = daimodel::v3(q.x, q.y, q.z);
    const double s = daimodel::length(axis);
    return s < 1e-9 ? Quat{} : about(axis, 2 * std::atan2(s, q.w) * share);
}

struct Motion {
    Quat q;
    V3   t = daimodel::v3(0, 0, 0);

    V3 operator()(V3 p) const { return daimodel::add(turn(q, p), t); }

    /* Turns by q about a point that itself ends up at `to`. */
    static Motion about_point(Quat q, V3 from, V3 to) { return { q, daimodel::sub(to, turn(q, from)) }; }
};

class Mix {
public:
    void add(const Motion &m, double weight) {
        const double same = real_.x * m.q.x + real_.y * m.q.y + real_.z * m.q.z + real_.w * m.q.w;
        const double w = same < 0 ? -weight : weight;
        const Quat d = Quat{ m.t.x / 2, m.t.y / 2, m.t.z / 2, 0 } * m.q;
        real_ = { real_.x + m.q.x * w, real_.y + m.q.y * w, real_.z + m.q.z * w, real_.w + m.q.w * w };
        dual_ = { dual_.x + d.x * w, dual_.y + d.y * w, dual_.z + d.z * w, dual_.w + d.w * w };
    }
    Motion result() const {
        const double n = std::sqrt(real_.x * real_.x + real_.y * real_.y + real_.z * real_.z + real_.w * real_.w);
        if (n < 1e-9) return {};
        const Quat q{ real_.x / n, real_.y / n, real_.z / n, real_.w / n };
        const Quat t = Quat{ dual_.x / n * 2, dual_.y / n * 2, dual_.z / n * 2, dual_.w / n * 2 } * Quat{ -q.x, -q.y, -q.z, q.w };
        return { q, daimodel::v3(t.x, t.y, t.z) };
    }

private:
    Quat real_{ 0, 0, 0, 0 }, dual_{ 0, 0, 0, 0 };
};

} // namespace daihuman

#endif
