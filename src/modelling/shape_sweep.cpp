// Loft (cross sections along a path) and lathe (a profile turned around Y).
// Both make quads, so the blockout modifiers apply to them like to any box.
#include "bvh.hpp"
#include "shapes.hpp"
#include "sweep.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
const double kFarAway = 50;  /* metres: outside any model */
const double kTip = 1e-4;   /* a radius below this closes the ring to a point */

using Ring = std::vector<V3>;

struct Section {
    double at, rx, ry;
};

bool read_sections(const Json &spec, std::vector<Section> &out, std::string *err) {
    const Json *r = spec.get("radius");
    if (!r) return fail(err, "loft needs \"radius\"");
    if (r->type == Json::NUMBER) {
        out = { { 0, r->number, r->number }, { 1, r->number, r->number } };
        return true;
    }
    for (size_t i = 0; i < r->size(); ++i) {
        const Json &e = *r->at(i);
        if (e.size() < 2) return fail(err, "loft radius entries are [at, r] or [at, rx, ry]");
        const double rx = e.at(1)->num();
        out.push_back({ e.at(0)->num(), rx, e.size() > 2 ? e.at(2)->num() : rx });
    }
    return out.empty() ? fail(err, "loft radius list is empty") : true;
}

Section section_at(const std::vector<Section> &list, double u) {
    if (u <= list.front().at) return list.front();
    for (size_t i = 1; i < list.size(); ++i) {
        if (u > list[i].at) continue;
        const Section &a = list[i - 1], &b = list[i];
        const double t = b.at > a.at ? (u - a.at) / (b.at - a.at) : 0;
        return { u, a.rx + (b.rx - a.rx) * t, a.ry + (b.ry - a.ry) * t };
    }
    return list.back();
}

/* Joins two rings of equal size; a collapsed ring (one point) becomes a fan. */
void stitch(daiblock::Solid &s, const Ring &a, const Ring &b) {
    const size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        if (a.size() == 1) daiblock::push_tri(s, a[0], b[j], b[i]);
        else if (b.size() == 1) daiblock::push_tri(s, a[i], a[j], b[0]);
        else daiblock::push_quad(s, a[i], a[j], b[j], b[i]);
    }
}

daiblock::Solid skin_rings(const std::vector<Ring> &rings, bool closed = false) {
    daiblock::Solid s;
    for (size_t i = 1; i < rings.size(); ++i) stitch(s, rings[i - 1], rings[i]);
    if (!closed && rings.front().size() > 1) {
        Ring cap(rings.front().rbegin(), rings.front().rend());
        s.polys.push_back(daiblock::make_poly(cap));
    }
    if (!closed && rings.back().size() > 1) s.polys.push_back(daiblock::make_poly(rings.back()));
    if (daiblock::volume(daiblock::finalise(s)) < 0) daiblock::flip(s);
    return s;
}

/* Where a cross section stands: `side` and `lift` span it. */
struct Frame { V3 centre, side, lift; };

/* Parallel transport: every frame keeps the side of the one before and only
 * loses the part that now points along the path, so a loft never twists. */
std::vector<Frame> frames_along(const Path &path, int rings) {
    std::vector<Frame> out;
    for (int i = 0; i <= rings; ++i) {
        const double u = static_cast<double>(i) / rings;
        const V3 tangent = path.tangent(u);
        const V3 up = std::fabs(tangent.y) > 0.95 ? v3(0, 0, 1) : v3(0, 1, 0);
        const V3 before = i ? out.back().side : cross(up, tangent);
        const V3 side = normalise(sub(before, mul(tangent, dot(before, tangent))));
        out.push_back({ path.position(u), side, cross(tangent, side) });
    }
    return out;
}

/* Around a loop the frame comes back turned; this much per loop undoes it. */
double closing_twist(const std::vector<Frame> &frames) {
    const Frame &a = frames.front(), &b = frames.back();
    return std::atan2(dot(a.side, b.lift), dot(a.side, b.side));
}

std::vector<Ring> loft_rings(const Path &path, const std::vector<Section> &sections,
                             int rings, int segments, double twist_deg) {
    const std::vector<Frame> frames = frames_along(path, rings);
    const double twist = twist_deg * kTau / 360.0 + (path.closed ? closing_twist(frames) : 0);
    std::vector<Ring> out;
    for (int i = 0; i <= rings; ++i) {
        const double u = static_cast<double>(i) / rings;
        const Frame &f = frames[i];
        const Section c = section_at(sections, u);
        if (std::max(c.rx, c.ry) < kTip) { out.push_back({ f.centre }); continue; }
        Ring ring;
        for (int k = 0; k < segments; ++k) {
            const double a = kTau * k / segments + twist * u;
            ring.push_back(add(f.centre, add(mul(f.side, c.rx * std::cos(a)), mul(f.lift, c.ry * std::sin(a)))));
        }
        out.push_back(ring);
    }
    if (path.closed) out.back() = out.front();
    return out;
}

/* Lays the path onto the parts built before, seen from `direction`: trim along
 * a window, a belt, piping. Where nothing is below, it stays where it was. */
bool lay_on_surface(const Json &spec, const ShapeContext &ctx, int rings, Path &path, std::string *err) {
    if (!ctx.surface || !spec.get("direction"))
        return fail(err, "\"on_surface\" needs a \"direction\" and a part before this one");
    const V3 towards = normalise(vector3(spec, "direction", v3(0, 1, 0)));
    const double lift = number(spec, "lift", 0);
    Path laid;
    laid.closed = path.closed;
    for (int i = 0; i <= rings; ++i) {
        V3 p = path.position(static_cast<double>(i) / rings);
        Hit hit;
        if (ctx.surface->ray(add(p, mul(towards, kFarAway)), mul(towards, -1), 2 * kFarAway, &hit))
            p = add(hit.point, mul(towards, lift));
        laid.points.push_back(p);
        laid.joints.push_back(-1);
    }
    if (laid.closed) laid.points.back() = laid.points.front();
    path = laid;
    return true;
}

} // namespace

TriMesh tube(const std::vector<V3> &points, bool closed, double radius, int segments) {
    Path path;
    path.points = points;
    path.closed = closed;
    if (closed) path.points.push_back(points.front());
    path.joints.assign(path.points.size(), -1);
    const int rings = static_cast<int>(path.points.size()) - 1;
    return from_solid(skin_rings(loft_rings(path, { { 0, radius, radius } }, rings, segments, 0), closed));
}

TriMesh tapered_tube(const std::vector<V3> &points, const std::vector<double> &radii, double spacing, int segments) {
    Path path;
    path.points = points;
    path.joints.assign(points.size(), -1);
    const double whole = path.length();
    std::vector<Section> sections;
    double along = 0;
    for (size_t i = 0; i < points.size(); ++i) {
        if (i) along += length(sub(points[i], points[i - 1]));
        sections.push_back({ along / whole, radii[i], radii[i] });
    }
    sections.back().rx = sections.back().ry = 0;
    const int rings = std::max(1, static_cast<int>(std::lround(whole / spacing)));
    return from_solid(skin_rings(loft_rings(path, sections, rings, segments, 0)));
}

bool build_loft(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Path path;
    if (!read_path(spec.get("path"), ctx.skeleton, path, err)) return false;
    path.smooth = flag(spec, "smooth", true);
    path.closed = flag(spec, "closed", false);
    if (path.closed) {
        path.points.push_back(path.points.front());
        path.joints.push_back(path.joints.front());
    }
    std::vector<Section> sections;
    if (!read_sections(spec, sections, err)) return false;
    const int rings = std::max(1, integer(spec, "rings", 16));
    if (flag(spec, "on_surface", false) && !lay_on_surface(spec, ctx, rings, path, err)) return false;
    const int segments = std::max(3, integer(spec, "segments", 12));
    const auto list = loft_rings(path, sections, rings, segments, number(spec, "twist", 0));
    if (!finish_solid(spec, skin_rings(list, path.closed), out, err)) return false;

    bool along_joints = false;
    for (int j : path.joints) along_joints = along_joints || j >= 0;
    if (!along_joints) return true;
    out.skin.resize(out.pos.size());
    for (size_t i = 0; i < out.pos.size(); ++i) {
        double best = 1e30, best_u = 0;
        for (int k = 0; k <= 64; ++k) {
            const double d = length(sub(out.pos[i], path.position(k / 64.0)));
            if (d < best) { best = d; best_u = k / 64.0; }
        }
        out.skin[i] = path.weights(best_u);
    }
    return true;
}

bool build_lathe(const Json &spec, const ShapeContext &, TriMesh &out, std::string *err) {
    const Json *profile = spec.get("profile");
    if (!profile || profile->size() < 2) return fail(err, "lathe needs a \"profile\" of [radius, height] pairs");
    const int segments = std::max(3, integer(spec, "segments", 24));
    std::vector<Ring> rings;
    for (size_t i = 0; i < profile->size(); ++i) {
        const Json &p = *profile->at(i);
        if (p.size() != 2) return fail(err, "lathe profile entries are [radius, height]");
        const double r = p.at(0)->num(), y = p.at(1)->num();
        Ring ring;
        if (r < kTip) ring.push_back(v3(0, y, 0));
        else
            for (int k = 0; k < segments; ++k)
                ring.push_back(v3(r * std::cos(kTau * k / segments), y, -r * std::sin(kTau * k / segments)));
        rings.push_back(ring);
    }
    const bool closed = flag(spec, "closed", false);     /* a tyre, a ring: no caps */
    if (closed) rings.push_back(rings.front());
    return finish_solid(spec, skin_rings(rings, closed), out, err);
}

} // namespace daimodel
