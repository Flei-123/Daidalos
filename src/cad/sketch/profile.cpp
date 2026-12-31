#include "profile.hpp"

#include "../geometry.hpp"

#include <algorithm>

namespace daicad {
namespace {

const double TANGENT_SINE = 1e-6;
const int SAMPLES_PER_ARC = 32;     /* enough to decide what lies inside what */

P2 left_of(P2 d) { return { -d.y, d.x }; }

std::vector<P2> sampled(const Loop &loop) {
    std::vector<P2> out;
    for (const Segment &s : loop) {
        const int steps = s.arc ? SAMPLES_PER_ARC : 1;
        for (int i = 0; i < steps; ++i) out.push_back(s.point((double)i / steps));
    }
    return out;
}

bool inside(P2 p, const std::vector<P2> &ring) {
    bool odd = false;
    for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const P2 a = ring[i], b = ring[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) odd = !odd;
    }
    return odd;
}

/* The corner between two offset neighbours. */
bool joint(const Segment &before, const Segment &after, double by, P2 *out, std::string *error) {
    const P2 in = before.tangent(1), on = after.tangent(0);
    if (std::fabs(cross2(in, on)) < TANGENT_SINE && dot2(in, on) > 0) {
        *out = before.b + left_of(in) * by;
        return true;
    }
    if (before.arc || after.arc) {
        *error = "a corner between an arc and its neighbour must be tangent for this operation";
        return false;
    }
    const P2 p = before.b + left_of(in) * by, q = after.a + left_of(on) * by;
    const double turn_sine = cross2(in, on);
    if (std::fabs(turn_sine) < TANGENT_SINE) { *error = "the outline folds back onto itself"; return false; }
    *out = p + in * (cross2(q - p, on) / turn_sine);
    return true;
}

}  // namespace

double dot2(P2 a, P2 b) { return a.x * b.x + a.y * b.y; }
double cross2(P2 a, P2 b) { return a.x * b.y - a.y * b.x; }
double length2(P2 a) { return std::hypot(a.x, a.y); }
P2 unit2(P2 a) { const double l = length2(a); return l > 0 ? a * (1 / l) : P2{ 0, 0 }; }

double Segment::radius() const { return length2(a - centre); }

P2 Segment::point(double t) const {
    if (t <= 0) return a;
    if (t >= 1) return b;
    if (!arc) return a + (b - a) * t;
    const P2 r = a - centre;
    const double angle = sweep * t, c = std::cos(angle), s = std::sin(angle);
    return centre + P2{ r.x * c - r.y * s, r.x * s + r.y * c };
}

P2 Segment::tangent(double t) const {
    if (!arc) return unit2(b - a);
    const P2 r = a - centre;
    const double angle = sweep * t, c = std::cos(angle), s = std::sin(angle);
    const P2 radial{ r.x * c - r.y * s, r.x * s + r.y * c };
    return unit2(sweep > 0 ? left_of(radial) : left_of(radial) * -1);
}

Segment line_segment(P2 a, P2 b) {
    Segment s;
    s.a = a;
    s.b = b;
    return s;
}

Segment arc_segment(P2 a, P2 b, P2 centre, bool ccw) {
    Segment s;
    s.a = a;
    s.b = b;
    s.arc = true;
    s.centre = centre;
    double sweep = std::atan2(b.y - centre.y, b.x - centre.x) - std::atan2(a.y - centre.y, a.x - centre.x);
    while (ccw && sweep <= 1e-12) sweep += TAU;
    while (!ccw && sweep >= -1e-12) sweep -= TAU;
    s.sweep = sweep;
    return s;
}

Loop circle_loop(P2 centre, double radius) {
    const P2 east = centre + P2{ radius, 0 }, west = centre - P2{ radius, 0 };
    return { arc_segment(east, west, centre, true), arc_segment(west, east, centre, true) };
}

double signed_area(const Loop &loop) {
    double sum = 0;
    for (const Segment &s : loop) {
        sum += cross2(s.a, s.b) / 2;
        if (s.arc) sum += s.radius() * s.radius() * (s.sweep - std::sin(s.sweep)) / 2;
    }
    return sum;
}

void reverse(Loop &loop) {
    std::reverse(loop.begin(), loop.end());
    for (Segment &s : loop) {
        std::swap(s.a, s.b);
        s.sweep = -s.sweep;
    }
}

bool nest(std::vector<Loop> loops, std::vector<Region> &out, std::string *error) {
    std::vector<std::vector<P2>> rings;
    for (const Loop &loop : loops) {
        if (std::fabs(signed_area(loop)) < 1e-9) { *error = "a loop of the sketch has no area"; return false; }
        rings.push_back(sampled(loop));
    }
    std::vector<std::vector<size_t>> around(loops.size());   /* loops that contain loop i */
    for (size_t i = 0; i < loops.size(); ++i)
        for (size_t j = 0; j < loops.size(); ++j)
            if (i != j && std::fabs(signed_area(loops[j])) > std::fabs(signed_area(loops[i])) &&
                inside(loops[i][0].point(0.5), rings[j]))
                around[i].push_back(j);
    std::vector<int> region_of(loops.size(), -1);
    for (size_t i = 0; i < loops.size(); ++i) {
        if (around[i].size() % 2) continue;
        if (signed_area(loops[i]) < 0) reverse(loops[i]);
        region_of[i] = (int)out.size();
        out.push_back({ loops[i], {} });
    }
    for (size_t i = 0; i < loops.size(); ++i) {
        if (around[i].size() % 2 == 0) continue;
        if (signed_area(loops[i]) > 0) reverse(loops[i]);
        for (size_t j : around[i])
            if (around[j].size() == around[i].size() - 1) out[(size_t)region_of[j]].holes.push_back(loops[i]);
    }
    return true;
}

bool round_corner(Loop &loop, size_t at, double radius, bool chamfer, std::string *error) {
    const size_t n = loop.size(), before = (at + n - 1) % n;
    if (radius <= 0) { *error = "a corner radius or chamfer must be above 0"; return false; }
    if (loop[before].arc || loop[at].arc) { *error = "only corners between two straight segments can be rounded"; return false; }
    const P2 corner = loop[at].a, in = loop[before].tangent(1), on = loop[at].tangent(0);
    const double bend = std::atan2(cross2(in, on), dot2(in, on));
    if (std::fabs(bend) < 1e-6) { *error = "there is no corner to round"; return false; }
    /* Distance from the corner to where the new edge leaves the old ones. */
    const double cut = chamfer ? radius : radius * std::tan(std::fabs(bend) / 2);
    if (cut > length2(loop[before].b - loop[before].a) + 1e-9 || cut > length2(loop[at].b - loop[at].a) + 1e-9) {
        *error = "the corner radius or chamfer is longer than an edge next to it";
        return false;
    }
    const P2 from = corner - in * cut, to = corner + on * cut;
    const Segment link = chamfer ? line_segment(from, to)
                                 : arc_segment(from, to, from + left_of(in) * (bend > 0 ? radius : -radius), bend > 0);
    loop[before].b = from;
    loop[at].a = to;
    loop.insert(loop.begin() + (long)at, link);
    /* An edge used up completely leaves no segment behind. */
    loop.erase(std::remove_if(loop.begin(), loop.end(),
                              [](const Segment &s) { return !s.arc && length2(s.b - s.a) < 1e-9; }),
               loop.end());
    return true;
}

bool offset(const Loop &loop, double by, Loop &out, std::string *error) {
    out = loop;
    if (by == 0) return true;
    const size_t n = loop.size();
    for (size_t i = 0; i < n; ++i) {
        P2 p;
        if (!joint(loop[(i + n - 1) % n], loop[i], by, &p, error)) return false;
        out[i].a = p;
        out[(i + n - 1) % n].b = p;
    }
    for (size_t i = 0; i < n; ++i) {
        const Segment &was = loop[i];
        if (!was.arc) {
            if (dot2(out[i].b - out[i].a, was.b - was.a) <= 0) { *error = "an edge is shorter than the chamfer, fillet or draft needs"; return false; }
        } else if (was.radius() - (was.sweep > 0 ? by : -by) < -1e-9) {
            *error = "an arc radius is smaller than the chamfer, fillet or draft needs";
            return false;
        }
    }
    return true;
}

}  // namespace daicad
