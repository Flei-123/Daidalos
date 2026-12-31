#include "surface.hpp"

namespace daicad {
namespace {

const double SAME_DIRECTION = 1e-9;
const double SAME_LENGTH = 1e-6;

struct Radial {
    double along;       /* height on the axis */
    double away;        /* distance from the axis */
    V3     out;         /* unit, from the axis to the point */
};

Radial radial(const Surface &s, V3 p) {
    const V3 q = sub(p, s.origin);
    Radial r;
    r.along = dot(q, s.axis);
    const V3 side = sub(q, mul(s.axis, r.along));
    r.away = length(side);
    r.out = r.away > 1e-12 ? mul(side, 1 / r.away) : v3(0, 0, 0);
    return r;
}

bool same_point(V3 a, V3 b) { return length(sub(a, b)) < SAME_LENGTH; }
bool same_value(double a, double b) { return std::fabs(a - b) < SAME_LENGTH; }

}  // namespace

double Surface::distance(V3 p) const {
    const Radial r = radial(*this, p);
    switch (kind) {
    case PLANE: return r.along;
    case CYLINDER: return r.away - radius;
    case CONE: return (r.away - r.along * std::tan(half_angle)) * std::cos(half_angle);
    case SPHERE: return length(sub(p, origin)) - radius;
    default: return std::hypot(r.away - radius, r.along) - minor;
    }
}

V3 Surface::gradient(V3 p) const {
    const Radial r = radial(*this, p);
    switch (kind) {
    case PLANE: return axis;
    case CYLINDER: return r.out;
    case CONE: return r.away > 1e-12 ? sub(mul(r.out, std::cos(half_angle)), mul(axis, std::sin(half_angle)))
                                     : v3(0, 0, 0);
    case SPHERE: {
        const V3 q = sub(p, origin);
        return length(q) > 1e-12 ? normalise(q) : v3(0, 0, 0);
    }
    default: {
        const V3 tube = add(mul(r.out, r.away - radius), mul(axis, r.along));
        return length(tube) > 1e-12 ? normalise(tube) : v3(0, 0, 0);
    }
    }
}

double Surface::angle(V3 p) const {
    const V3 x = reference_direction(axis), y = cross(axis, x), q = sub(p, origin);
    const double a = std::atan2(dot(q, y), dot(q, x));
    return a < 0 ? a + TAU : a;
}

Surface canonical(Surface s) {
    s.axis = normalise(s.axis);
    if (s.kind == Surface::CONE) return s;      /* apex and opening already say it all */
    const V3 x = reference_direction(s.axis);
    /* The sign of the axis means nothing for these; pick the one that
     * reference_direction was made from. */
    const V3 d = s.axis;
    if (d.z < -1e-9 || (std::fabs(d.z) <= 1e-9 && (d.y < -1e-9 || (std::fabs(d.y) <= 1e-9 && x.y < 0 && d.x < 0))))
        s.axis = mul(d, -1);
    if (s.kind == Surface::PLANE) s.origin = mul(s.axis, dot(s.origin, s.axis));
    if (s.kind == Surface::CYLINDER) s.origin = sub(s.origin, mul(s.axis, dot(s.origin, s.axis)));
    return s;
}

bool same_surface(const Surface &a, const Surface &b) {
    if (a.kind != b.kind) return false;
    if (a.kind != Surface::SPHERE) {
        const double d = dot(a.axis, b.axis);
        if (d < 1 - SAME_DIRECTION) return false;
    }
    return same_point(a.origin, b.origin) && same_value(a.radius, b.radius) && same_value(a.minor, b.minor) &&
           std::fabs(a.half_angle - b.half_angle) < 1e-9;
}

Surface moved(const Surface &s, const Rigid &by) {
    Surface out = s;
    out.origin = by.point(s.origin);
    out.axis = by.direction(s.axis);
    return canonical(out);
}

int SurfaceTable::tag(const Surface &wanted, int patch) {
    const Surface s = canonical(wanted);
    int id = -1;
    for (size_t i = 0; i < surfaces_.size() && id < 0; ++i)
        if (same_surface(surfaces_[i], s)) id = (int)i;
    if (id < 0) {
        id = (int)surfaces_.size();
        surfaces_.push_back(s);
    }
    for (size_t i = 0; i < tags_.size(); ++i)
        if (tags_[i].surface == id && tags_[i].patch == patch) return (int)i;
    tags_.push_back({ id, patch });
    return (int)tags_.size() - 1;
}

}  // namespace daicad
