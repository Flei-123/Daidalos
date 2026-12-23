// Loft (cross sections along a path) and lathe (a profile turned around Y).
// Both make quads, so the blockout modifiers apply to them like to any box.
#include "shapes.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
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

daiblock::Solid skin_rings(const std::vector<Ring> &rings) {
    daiblock::Solid s;
    for (size_t i = 1; i < rings.size(); ++i) stitch(s, rings[i - 1], rings[i]);
    if (rings.front().size() > 1) {
        Ring cap(rings.front().rbegin(), rings.front().rend());
        s.polys.push_back(daiblock::make_poly(cap));
    }
    if (rings.back().size() > 1) s.polys.push_back(daiblock::make_poly(rings.back()));
    if (daiblock::volume(daiblock::finalise(s)) < 0) daiblock::flip(s);
    return s;
}

std::vector<Ring> loft_rings(const Path &path, const std::vector<Section> &sections,
                             int rings, int segments, double twist_deg) {
    std::vector<Ring> out;
    V3 side = v3(1, 0, 0);
    for (int i = 0; i <= rings; ++i) {
        const double u = static_cast<double>(i) / rings;
        const V3 centre = path.position(u), tangent = path.tangent(u);
        if (i == 0) {
            const V3 up = std::fabs(tangent.y) > 0.95 ? v3(0, 0, 1) : v3(0, 1, 0);
            side = normalise(cross(up, tangent));
        }
        /* parallel transport: keep the previous side, only remove the part
         * that now points along the path, so the loft never twists by itself */
        side = normalise(sub(side, mul(tangent, dot(side, tangent))));
        const V3 lift = cross(tangent, side);
        const Section c = section_at(sections, u);
        if (std::max(c.rx, c.ry) < kTip) { out.push_back({ centre }); continue; }
        Ring ring;
        for (int k = 0; k < segments; ++k) {
            const double a = kTau * k / segments + twist_deg * u * kTau / 360.0;
            ring.push_back(add(centre, add(mul(side, c.rx * std::cos(a)), mul(lift, c.ry * std::sin(a)))));
        }
        out.push_back(ring);
    }
    return out;
}

} // namespace

bool build_loft(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Path path;
    if (!read_path(spec.get("path"), ctx.skeleton, path, err)) return false;
    path.smooth = flag(spec, "smooth", true);
    std::vector<Section> sections;
    if (!read_sections(spec, sections, err)) return false;
    const int rings = std::max(1, integer(spec, "rings", 16));
    const int segments = std::max(3, integer(spec, "segments", 12));
    const auto list = loft_rings(path, sections, rings, segments, number(spec, "twist", 0));
    if (!finish_solid(spec, skin_rings(list), out, err)) return false;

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
    return finish_solid(spec, skin_rings(rings), out, err);
}

} // namespace daimodel
