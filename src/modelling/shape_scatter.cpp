// Many small closed elements along paths: needles, spikes, teeth, leaves.
// Their UV is (random shade, base-to-tip), which a gradient material reads.
#include "shapes.hpp"

#include "bvh.hpp"
#include "noise.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kTau = 6.28318530717958647692;
const double kGolden = 137.50776405003785;   /* degrees; never repeats a roll */

struct Element {
    V3     base, dir, side;
    double length = 0.1, width = 0.02, shade = 0.5;
    int    sides = 3;
    double flatten = 1.0;   /* width across / width along the second axis */
    double bulge = 0.0;     /* 0: cone from the base | else widest at this fraction */
    int    rows = 1;        /* rings between base and tip: a leaf that bends needs a few */
    bool   card = false;    /* a kite that carries a cutout picture */
    double bend = 0, fold = 0;   /* radians: over its length | each half up from the midrib */
};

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
    range(spec, "scale", &s.scale0, &s.scale1);
    range(spec, "angle", &s.angle0, &s.angle1);
    if (spec.get("direction")) {
        s.fixed_direction = true;
        s.direction = normalise(vector3(spec, "direction", s.direction));
    }
    return true;
}

/* Where a leaf's spine is at a fraction of its length, and which way it goes. */
struct Spine { V3 at, dir, other; };

Spine spine_at(const Element &e, double t) {
    const V3 other = normalise(cross(e.dir, e.side));
    if (e.bend == 0) return { add(e.base, mul(e.dir, e.length * t)), e.dir, other };
    const double a = e.bend * t, r = e.length / e.bend;      /* an arc, falling towards `other` */
    return { add(e.base, add(mul(e.dir, r * std::sin(a)), mul(other, r * (1 - std::cos(a))))),
             add(mul(e.dir, std::cos(a)), mul(other, std::sin(a))),
             sub(mul(other, std::cos(a)), mul(e.dir, std::sin(a))) };
}

/* Width of a leaf at t: full at the bulge, nothing at both ends. */
double breadth(double t, double bulge) {
    const double d = t < bulge ? (bulge - t) / bulge : (t - bulge) / (1 - bulge);
    return std::sqrt(std::max(0.0, 1 - d * d * (0.35 + 0.65 * d)));
}

/* Four corners: base, tip and one on either side, which hang a little lower, so
 * that the kite has an upper and a lower side and is a closed body. */
void emit_card(TriMesh &m, const Element &e, const Weights *w) {
    const uint32_t first = static_cast<uint32_t>(m.pos.size());
    const V3 down = normalise(cross(e.dir, e.side)), middle = add(e.base, mul(e.dir, e.length * e.bulge));
    const double half = 0.5 * e.width;
    auto put = [&](V3 p, double u, double v) {
        m.pos.push_back(p);
        m.uv.push_back(Uv{ { static_cast<float>(u), static_cast<float>(v) } });
        if (w) m.skin.push_back(*w);
    };
    auto wing = [&](double way) {
        return add(middle, add(mul(e.side, way * half * std::cos(e.fold)), mul(down, half * std::sin(e.fold))));
    };
    put(e.base, 0.5, 0);
    put(add(e.base, mul(e.dir, e.length)), 0.5, 1);
    put(wing(1), 0, e.bulge);           /* `side` is on the right when looking along `dir`, x of the picture on the left */
    put(wing(-1), 1, e.bulge);
    for (uint32_t corner : { 0, 1, 3, 0, 2, 1, 0, 3, 2, 1, 2, 3 }) m.idx.push_back(first + corner);
}

/* Rings from base to tip. Always closed. */
void emit(TriMesh &m, const Element &e, const Weights *w) {
    const uint32_t first = static_cast<uint32_t>(m.pos.size()), sides = static_cast<uint32_t>(e.sides);
    const float u = static_cast<float>(e.shade);
    auto put = [&](V3 p, double v) {
        m.pos.push_back(p);
        m.uv.push_back(Uv{ { u, static_cast<float>(v) } });
        if (w) m.skin.push_back(*w);
    };
    const bool bulged = e.bulge > 0;
    for (int row = 0; row < e.rows; ++row) {
        const double t = e.rows > 1 ? (row + 0.6) / (e.rows + 0.2) : bulged ? e.bulge : 0;
        const double half = 0.5 * e.width * (e.rows > 1 ? breadth(t, e.bulge) : 1);
        const Spine s = spine_at(e, t);
        for (int i = 0; i < e.sides; ++i) {
            const double a = kTau * i / e.sides, out = half * std::cos(a);
            const double across = 0.5 * e.width * e.flatten * std::sin(a) - std::fabs(out) * std::sin(e.fold);
            put(add(s.at, add(mul(e.side, out * std::cos(e.fold)), mul(s.other, across))), t);
        }
    }
    const uint32_t last = first + (e.rows - 1) * sides, tip = last + sides, root = tip + 1;
    put(spine_at(e, 1).at, 1.0);
    if (bulged) put(e.base, 0.0);
    for (uint32_t i = 0; i < sides; ++i) {
        const uint32_t j = (i + 1) % sides;
        for (uint32_t ring = first; ring < last; ring += sides)
            m.idx.insert(m.idx.end(), { ring + i, ring + j, ring + sides + j, ring + i, ring + sides + j, ring + sides + i });
        m.idx.insert(m.idx.end(), { last + i, last + j, tip });
        if (bulged) m.idx.insert(m.idx.end(), { first + j, first + i, root });
    }
    if (!bulged)
        for (uint32_t i = 1; i + 1 < sides; ++i)
            m.idx.insert(m.idx.end(), { first, first + i + 1, first + i });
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
    const V3 ref = std::fabs(e.dir.y) > 0.95 ? v3(1, 0, 0) : v3(0, 1, 0);
    e.side = normalise(cross(e.dir, ref));
    return e;
}

} // namespace

bool build_scatter(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    Settings s;
    if (!read_settings(spec, s, err)) return false;
    std::vector<Path> paths;
    const Json *list = spec.get("paths");
    const size_t n = list ? list->size() : 1;
    for (size_t i = 0; i < n; ++i) {
        Path p;
        if (!read_path(list ? list->at(i) : spec.get("path"), ctx.skeleton, p, err)) return false;
        p.smooth = flag(spec, "smooth", true);
        paths.push_back(p);
    }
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
        (e.card ? emit_card : emit)(out, e, skinned ? &w : nullptr);
    }
    compute_normals(out, 40);
    return true;
}

} // namespace daimodel
