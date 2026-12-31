// Vectors, sketch planes and rigid motions of the CAD kernel. Units are millimetres,
// Z is up, angles are radians inside the kernel and degrees in recipes.
#ifndef DAI_CAD_GEOMETRY_HPP
#define DAI_CAD_GEOMETRY_HPP

#include "dai_blockout.h"

#include <cmath>

namespace daicad {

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

const double PI = 3.14159265358979323846;
const double TAU = 2 * PI;
inline double radians(double deg) { return deg * PI / 180.0; }

/* Lengths below this are the same place. Far above double noise, far below anything
 * that can be machined. */
const double LINEAR_TOL = 1e-6;

/* A sketch plane: x and y span it, normal = x cross y. */
struct Frame {
    V3 origin = v3(0, 0, 0), x = v3(1, 0, 0), y = v3(0, 1, 0), normal = v3(0, 0, 1);
    V3 at(double u, double v, double w = 0) const {
        return add(origin, add(mul(x, u), add(mul(y, v), mul(normal, w))));
    }
};

/* The same axis always yields the same zero direction, whichever way it points, so
 * coaxial surfaces from different features are faceted at identical angles. */
inline V3 reference_direction(V3 axis) {
    V3 d = normalise(axis);
    const bool flip = d.z < -1e-9 || (std::fabs(d.z) <= 1e-9 && (d.y < -1e-9 || (std::fabs(d.y) <= 1e-9 && d.x < 0)));
    if (flip) d = mul(d, -1);
    if (std::fabs(d.z) > 1 - 1e-9) return v3(1, 0, 0);
    return normalise(cross(v3(0, 0, 1), d));
}

/* Rodrigues: `p` turned by `angle` around the line through `origin` along unit `axis`. */
inline V3 turn(V3 p, V3 origin, V3 axis, double angle) {
    const V3 q = sub(p, origin);
    const double c = std::cos(angle), s = std::sin(angle);
    return add(origin, add(mul(q, c), add(mul(cross(axis, q), s), mul(axis, dot(axis, q) * (1 - c)))));
}

/* Columns of a rotation plus a move; applied as R p + t. */
struct Rigid {
    V3 cx = v3(1, 0, 0), cy = v3(0, 1, 0), cz = v3(0, 0, 1), move = v3(0, 0, 0);
    V3 direction(V3 d) const { return add(mul(cx, d.x), add(mul(cy, d.y), mul(cz, d.z))); }
    V3 point(V3 p) const { return add(direction(p), move); }
};

/* XYZ euler degrees, then the move: the order the modelling recipes use. */
inline Rigid rigid(V3 rotate_deg, V3 move) {
    Rigid r;
    V3 *columns[3] = { &r.cx, &r.cy, &r.cz };
    for (V3 *c : columns) {
        *c = turn(*c, v3(0, 0, 0), v3(1, 0, 0), radians(rotate_deg.x));
        *c = turn(*c, v3(0, 0, 0), v3(0, 1, 0), radians(rotate_deg.y));
        *c = turn(*c, v3(0, 0, 0), v3(0, 0, 1), radians(rotate_deg.z));
    }
    r.move = move;
    return r;
}

}  // namespace daicad

#endif
