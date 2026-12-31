#include "curves.hpp"

#include "project.hpp"
#include "spline.hpp"

#include <algorithm>

namespace daicad {
namespace {

const double ON_CURVE = 1e-6;   /* mm */

bool is_line(const std::vector<V3> &p) {
    const V3 chord = sub(p.back(), p.front());
    if (length(chord) < LINEAR_TOL) return false;
    const V3 u = normalise(chord);
    for (const V3 &q : p)
        if (length(cross(sub(q, p.front()), u)) > ON_CURVE) return false;
    return true;
}

bool is_circle(const std::vector<V3> &p, Curve &out) {
    if (p.size() < 3) return false;
    const V3 a = p.front(), b = p[p.size() / 2], c = p.back();
    const V3 ab = sub(b, a), ac = sub(c, a), n = cross(ab, ac);
    const double area2 = dot(n, n);
    if (area2 < 1e-18) return false;
    const V3 to_centre = mul(add(mul(cross(n, ab), dot(ac, ac)), mul(cross(ac, n), dot(ab, ab))), 1 / (2 * area2));
    out.kind = Curve::CIRCLE;
    out.centre = add(a, to_centre);
    out.axis = normalise(n);        /* a, b, c turn counter clockwise around it */
    out.radius = length(to_centre);
    out.xdir = normalise(sub(a, out.centre));
    for (const V3 &q : p) {
        const V3 r = sub(q, out.centre);
        if (std::fabs(dot(r, out.axis)) > ON_CURVE || std::fabs(length(r) - out.radius) > ON_CURVE) return false;
    }
    return true;
}

/* The only ellipses there are here: a plane cutting a cylinder at a slant. */
bool is_ellipse(const std::vector<Surface> &surfaces, const std::vector<int> &ids, const std::vector<V3> &p, Curve &out) {
    const Surface *plane = nullptr, *cylinder = nullptr;
    for (int id : ids) {
        const Surface &s = surfaces[(size_t)id];
        if (s.kind == Surface::PLANE) plane = &s;
        if (s.kind == Surface::CYLINDER) cylinder = &s;
    }
    if (!plane || !cylinder || p.size() < 3) return false;
    const double slant = dot(plane->axis, cylinder->axis);
    if (std::fabs(slant) < 1e-6 || std::fabs(slant) > 1 - 1e-9) return false;
    out.kind = Curve::ELLIPSE;
    const double along = dot(sub(plane->origin, cylinder->origin), plane->axis) / slant;
    out.centre = add(cylinder->origin, mul(cylinder->axis, along));
    out.xdir = normalise(sub(cylinder->axis, mul(plane->axis, slant)));
    out.radius = cylinder->radius / std::fabs(slant);
    out.minor = cylinder->radius;
    const V3 turning = cross(sub(p[p.size() / 2], p.front()), sub(p.back(), p.front()));
    out.axis = dot(turning, plane->axis) < 0 ? mul(plane->axis, -1) : plane->axis;
    const V3 y = cross(out.axis, out.xdir);
    for (const V3 &q : p) {
        const V3 r = sub(q, out.centre);
        const double u = dot(r, out.xdir) / out.radius, v = dot(r, y) / out.minor;
        if (std::fabs(dot(r, out.axis)) > ON_CURVE || std::fabs(u * u + v * v - 1) > 1e-6) return false;
    }
    return true;
}

/* Halves every step a few times, keeping the new points on the surfaces. */
std::vector<V3> denser(const std::vector<Surface> &surfaces, const std::vector<int> &ids, std::vector<V3> p, int rounds) {
    for (int r = 0; r < rounds; ++r) {
        std::vector<V3> out{ p[0] };
        for (size_t i = 0; i + 1 < p.size(); ++i) {
            out.push_back(project(surfaces, ids, mul(add(p[i], p[i + 1]), 0.5)));
            out.push_back(p[i + 1]);
        }
        p.swap(out);
    }
    return p;
}

/* Points crowded together make a spline wiggle: the booleans leave them where they
 * split a chord close to its end. */
std::vector<V3> evenly(const std::vector<V3> &p) {
    double total = 0;
    for (size_t i = 1; i < p.size(); ++i) total += length(sub(p[i], p[i - 1]));
    const double least = total / (double)(p.size() - 1) / 3;
    std::vector<V3> out{ p.front() };
    for (size_t i = 1; i + 1 < p.size(); ++i)
        if (length(sub(p[i], out.back())) >= least && length(sub(p.back(), p[i])) >= least) out.push_back(p[i]);
    out.push_back(p.back());
    return out;
}

/* The way the curve runs at one of its ends: along both surfaces, or where they
 * only touch, as the neighbouring points say. */
V3 end_direction(const std::vector<Surface> &surfaces, const std::vector<int> &ids, const std::vector<V3> &p, size_t at) {
    const size_t a = at ? at - 2 : 0;
    const V3 about = at ? add(mul(p[a], 0.5), add(mul(p[a + 1], -2), mul(p[a + 2], 1.5)))
                        : add(mul(p[0], -1.5), add(mul(p[1], 2), mul(p[2], -0.5)));
    if (ids.size() == 2) {
        const V3 both = cross(surfaces[(size_t)ids[0]].gradient(p[at]), surfaces[(size_t)ids[1]].gradient(p[at]));
        if (length(both) > 1e-3) return mul(normalise(both), dot(both, about) < 0 ? -1 : 1);
    }
    return normalise(about);
}

}  // namespace

Curve fit_curve(const std::vector<Surface> &surfaces, const std::vector<int> &ids, const std::vector<V3> &points) {
    /* One step more than the mesh has: a single facet of an arc would pass for a line. */
    const std::vector<V3> p = denser(surfaces, ids, points, 1);
    Curve out;
    if (is_line(p)) return out;
    if (is_circle(p, out) || is_ellipse(surfaces, ids, p, out)) return out;
    /* Each round halves the steps: an error of h^4 falls sixteenfold. */
    const std::vector<V3> fine = denser(surfaces, ids, evenly(p), 2);
    out.kind = Curve::SPLINE;
    spline_through(fine, end_direction(surfaces, ids, fine, 0), end_direction(surfaces, ids, fine, fine.size() - 1), out);
    return out;
}

}  // namespace daicad
