// Many small closed elements along paths: needles, spikes, teeth, leaves.
// Their UV is (random shade, base-to-tip), which a gradient material reads.
#include "shapes.hpp"

#include "bvh.hpp"
#include "noise.hpp"
#include "scatter_element.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
const double kGolden = 137.50776405003785;   /* degrees; never repeats a roll */

struct Settings {
    double length = 0.1, width = 0.02, flatten = 1.0, bulge = 0.0;
    int    sides = 3, rows = 1;
    bool   card = false;
    double bend = 0, fold = 0;
    double scale0 = 1, scale1 = 1, angle0 = 60, angle1 = 60, droop = 0, jitter = 0.15;
    bool   fixed_direction = false;
    V3     direction = v3(0, 1, 0);
    bool   flat = false;    /* left and right of the path in turn, level with it */
    bool   lying = false;   /* flat on the ground, pointing anywhere */
    double stray = 0;       /* metres the base may be from the path, level */
    double sink = 0;        /* share of its length an element begins behind the path */
    double round = 0;       /* 1 = lit like the rounded whole they make up, not one by one */
    std::vector<PictureCell> pictures;
};

bool read_settings(const Json &spec, Settings &s, std::string *err) {
    const std::string kind = text(spec, "element", "needle");
    if (kind == "needle") { s.sides = 3; }
    else if (kind == "cone") { s.sides = 8; }
    else if (kind == "leaf") { s.sides = 4; s.flatten = 0.15; s.bulge = 0.4; }
    else if (kind == "blade") { s.sides = 4; s.flatten = 0.04; s.bulge = 0.4; s.rows = 4; s.bend = 50; s.fold = 15; }
    else if (kind == "card") { s.card = true; s.bulge = 0.32; s.fold = 12; }
    else return fail(err, "unknown scatter element \"" + kind + "\"");
    s.length = number(spec, "length", s.length);
    s.width = number(spec, "width", s.width);
    s.sides = std::max(3, integer(spec, "sides", s.sides));
    s.flatten = number(spec, "flatten", s.flatten);
    s.bulge = number(spec, "bulge", s.bulge);
    s.rows = std::max(1, std::min(16, integer(spec, "rows", s.rows)));
    if (s.rows > 1) s.bulge = std::max(0.05, std::min(0.95, s.bulge));
    s.bend = number(spec, "bend", s.bend) * kTau / 360;
    s.fold = number(spec, "fold", s.fold) * kTau / 360;
    s.droop = number(spec, "droop", 0);
    s.jitter = number(spec, "jitter", s.jitter);
    s.flat = flag(spec, "flat", false);
    s.lying = flag(spec, "lying", false);
    s.stray = number(spec, "stray", 0);
    s.sink = number(spec, "sink", 0);
    s.round = std::max(0.0, std::min(1.0, number(spec, "round", 0)));
    range(spec, "scale", &s.scale0, &s.scale1);
    range(spec, "angle", &s.angle0, &s.angle1);
    if (spec.get("direction")) {
        s.fixed_direction = true;
        s.direction = normalise(vector3(spec, "direction", s.direction));
    }
    return true;
}

struct Placement {
    size_t path;
    double u, order;   /* position on that path, 0..1 over all paths */
};

std::vector<Placement> spread(const std::vector<Path> &paths, int count, double from, double to) {
    std::vector<double> lengths;
    double total = 0;
    for (const Path &p : paths) { lengths.push_back(p.length()); total += lengths.back(); }
    std::vector<Placement> out;
    for (int i = 0; i < count && total > 0; ++i) {
        const double order = (i + 0.5) / count;
        double at = order * total;
        size_t p = 0;
        while (p + 1 < paths.size() && at > lengths[p]) at -= lengths[p++];
        out.push_back({ p, from + (to - from) * std::min(1.0, at / lengths[p]), order });
    }
    return out;
}

Element place(const Path &path, const Placement &at, const Settings &s, uint32_t seed, int i) {
    auto rnd = [&](int k) { return hash01(hash3(i, k, 7, seed)) * 2 - 1; };
    Element e;
    const V3 tangent = path.tangent(at.u);
    const double size = (s.scale0 + (s.scale1 - s.scale0) * at.u) * (1 + s.jitter * rnd(1));
    e.base = path.position(at.u);
    if (s.stray > 0) e.base = add(e.base, v3(s.stray * rnd(5), 0, s.stray * rnd(6)));
    e.length = s.length * size;
    e.width = s.width * size;
    e.sides = s.sides;
    e.card = s.card;
    e.flatten = s.flatten;
    e.bulge = s.bulge;
    e.rows = s.rows;
    e.bend = s.bend * (1 + s.jitter * rnd(4));
    e.fold = s.fold;
    e.picture = s.pictures[hash3(i, 10, 7, seed) % s.pictures.size()];
    e.shade = hash01(hash3(i, 9, 7, seed));
    const V3 up = std::fabs(tangent.y) > 0.95 ? v3(1, 0, 0) : v3(0, 1, 0);
    const V3 a = normalise(cross(tangent, up)), b = cross(a, tangent);
    const double roll = ((s.flat ? i * 180.0 : i * kGolden) + 40 * s.jitter * rnd(2)) * kTau / 360;
    const V3 around = add(mul(a, std::cos(roll)), mul(b, std::sin(roll)));
    if (s.lying) {
        e.dir = v3(std::cos(roll), 0, std::sin(roll));
    } else if (s.fixed_direction) {
        e.dir = normalise(add(s.direction, mul(around, s.jitter)));
    } else {
        const double angle = (s.angle0 + (s.angle1 - s.angle0) * at.u + 25 * s.jitter * rnd(3)) * kTau / 360;
        e.dir = normalise(add(mul(tangent, std::cos(angle)), mul(around, std::sin(angle))));
    }
    e.dir = normalise(add(e.dir, v3(0, -s.droop, 0)));
    e.base = sub(e.base, mul(e.dir, s.sink * e.length));
    const V3 ref = std::fabs(e.dir.y) > 0.95 ? v3(1, 0, 0) : v3(0, 1, 0);
    e.side = normalise(cross(e.dir, ref));
    /* cards that all stand up would all look the same way, and be a line from beside */
    if (s.card && s.fixed_direction) e.side = add(mul(e.side, std::cos(roll)), mul(cross(e.dir, e.side), std::sin(roll)));
    return e;
}

/* Away from the middle of the part of the crown a point belongs to. */
V3 outwards(V3 p, const std::vector<CrownBall> &crown) {
    double nearest = 1e30;
    V3 way = v3(0, 1, 0);
    for (const CrownBall &b : crown) {
        const V3 d = sub(p, b.at), inside = v3(d.x / b.radii.x, d.y / b.radii.y, d.z / b.radii.z);
        if (length(inside) >= nearest) continue;
        nearest = length(inside);
        way = v3(inside.x / b.radii.x, inside.y / b.radii.y, inside.z / b.radii.z);
    }
    return normalise(way);
}

CrownBall ball_around(const TriMesh &m) {
    V3 lo, hi;
    bounds(m, &lo, &hi);
    const V3 half = mul(sub(hi, lo), 0.5);
    return { add(lo, half), v3(std::max(half.x, 1e-3), std::max(half.y, 1e-3), std::max(half.z, 1e-3)) };
}

/* Single leaves face any way, and a crown of them glitters; the eye wants to see light and shade of the whole. */
void light_as_a_whole(TriMesh &m, const Growth *growth, double share) {
    if (share <= 0 || m.empty()) return;
    const std::vector<CrownBall> crown = growth && !growth->crown.empty() ? growth->crown : std::vector<CrownBall>{ ball_around(m) };
    for (size_t i = 0; i < m.pos.size(); ++i) m.nrm[i] = normalise(lerp(m.nrm[i], outwards(m.pos[i], crown), share));
}

/* Listed ones, or the branches of a growth, as thin as "thickness" says. */
bool read_paths(const Json &spec, const ShapeContext &ctx, const Growth *growth, std::vector<Path> &out, std::string *err) {
    if (growth) {
        double lo = 0, hi = 1e9;
        range(spec, "thickness", &lo, &hi);
        out = stretches(*growth, lo, hi);
        return !out.empty() || fail(err, "no branch has a \"thickness\" inside this range");
    }
    const Json *list = spec.get("paths");
    const size_t n = list ? list->size() : 1;
    for (size_t i = 0; i < n; ++i) {
        Path p;
        if (!read_path(list ? list->at(i) : spec.get("path"), ctx.skeleton, p, err)) return false;
        p.smooth = flag(spec, "smooth", true);
        out.push_back(p);
    }
    return true;
}

} // namespace

bool build_scatter(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Settings s;
    if (!read_settings(spec, s, err) || !read_picture_choice(spec, ctx.pictures, s.pictures, err)) return false;
    const Growth *growth = nullptr;
    if (spec.get("growth") && !(growth = growth_of(spec, ctx.growths, err))) return false;
    std::vector<Path> paths;
    if (!read_paths(spec, ctx, growth, paths, err)) return false;
    bool skinned = false;
    for (const Path &p : paths)
        for (int j : p.joints) skinned = skinned || j >= 0;
    double from = 0, to = 1;
    range(spec, "span", &from, &to);
    const bool seated = flag(spec, "on_surface", false);
    if (seated && (!ctx.surface || !s.fixed_direction))
        return fail(err, "\"on_surface\" needs a \"direction\" and a part before this one");
    const uint32_t seed = static_cast<uint32_t>(integer(spec, "seed", 1));
    const std::vector<Placement> spots = spread(paths, std::max(0, integer(spec, "count", 10)), from, to);
    for (size_t i = 0; i < spots.size(); ++i) {
        const Path &path = paths[spots[i].path];
        Element e = place(path, spots[i], s, seed, static_cast<int>(i));
        if (seated) {
            /* cast from far outside against the direction: the first hit is
             * the outermost skin, sink the base a little into it */
            Hit h;
            const V3 from_far = add(e.base, mul(s.direction, 4.0));
            if (!ctx.surface->ray(from_far, mul(s.direction, -1), 8.0, &h)) continue;
            e.base = sub(h.point, mul(s.direction, e.length * 0.12));
        }
        const Weights w = path.weights(spots[i].u);
        emit(out, e, skinned ? &w : nullptr);
    }
    compute_normals(out, 40);
    light_as_a_whole(out, growth, s.round);
    return true;
}

} // namespace daimodel
