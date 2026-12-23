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
};

struct Settings {
    double length = 0.1, width = 0.02, flatten = 1.0, bulge = 0.0;
    int    sides = 3;
    double scale0 = 1, scale1 = 1, angle0 = 60, angle1 = 60, droop = 0, jitter = 0.15;
    bool   fixed_direction = false;
    V3     direction = v3(0, 1, 0);
};

bool read_settings(const Json &spec, Settings &s, std::string *err) {
    const std::string kind = text(spec, "element", "needle");
    if (kind == "needle") { s.sides = 3; }
    else if (kind == "cone") { s.sides = 8; }
    else if (kind == "leaf") { s.sides = 4; s.flatten = 0.15; s.bulge = 0.4; }
    else return fail(err, "unknown scatter element \"" + kind + "\"");
    s.length = number(spec, "length", s.length);
    s.width = number(spec, "width", s.width);
    s.sides = std::max(3, integer(spec, "sides", s.sides));
    s.flatten = number(spec, "flatten", s.flatten);
    s.droop = number(spec, "droop", 0);
    s.jitter = number(spec, "jitter", s.jitter);
    range(spec, "scale", &s.scale0, &s.scale1);
    range(spec, "angle", &s.angle0, &s.angle1);
    if (spec.get("direction")) {
        s.fixed_direction = true;
        s.direction = normalise(vector3(spec, "direction", s.direction));
    }
    return true;
}

/* Base ring, optional widest ring, tip. Always closed. */
void emit(TriMesh &m, const Element &e, const Weights *w) {
    const V3 other = normalise(cross(e.dir, e.side));
    const uint32_t first = static_cast<uint32_t>(m.pos.size());
    const float u = static_cast<float>(e.shade);
    auto put = [&](V3 p, double v) {
        m.pos.push_back(p);
        m.uv.push_back(Uv{ { u, static_cast<float>(v) } });
        if (w) m.skin.push_back(*w);
    };
    const bool bulged = e.bulge > 0;
    const double ring_at = bulged ? e.bulge : 0;
    const V3 centre = add(e.base, mul(e.dir, e.length * ring_at));
    for (int i = 0; i < e.sides; ++i) {
        const double a = kTau * i / e.sides;
        const V3 r = add(mul(e.side, 0.5 * e.width * std::cos(a)), mul(other, 0.5 * e.width * e.flatten * std::sin(a)));
        put(add(centre, r), ring_at);
    }
    const uint32_t tip = first + e.sides, root = tip + 1;
    put(add(e.base, mul(e.dir, e.length)), 1.0);
    if (bulged) put(e.base, 0.0);
    for (int i = 0; i < e.sides; ++i) {
        const uint32_t a = first + i, b = first + (i + 1) % e.sides;
        m.idx.insert(m.idx.end(), { a, b, tip });
        if (bulged) m.idx.insert(m.idx.end(), { b, a, root });
    }
    if (!bulged)
        for (int i = 1; i + 1 < e.sides; ++i)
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
    e.length = s.length * size;
    e.width = s.width * size;
    e.sides = s.sides;
    e.flatten = s.flatten;
    e.bulge = s.bulge;
    e.shade = hash01(hash3(i, 9, 7, seed));
    const V3 up = std::fabs(tangent.y) > 0.95 ? v3(1, 0, 0) : v3(0, 1, 0);
    const V3 a = normalise(cross(tangent, up)), b = cross(a, tangent);
    const double roll = (i * kGolden + 40 * s.jitter * rnd(2)) * kTau / 360;
    const V3 around = add(mul(a, std::cos(roll)), mul(b, std::sin(roll)));
    if (s.fixed_direction) {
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
        emit(out, e, skinned ? &w : nullptr);
    }
    compute_normals(out, 40);
    return true;
}

} // namespace daimodel
