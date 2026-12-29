#include "layers.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace daihuman {

using namespace daimodel;

namespace {

const double GAP = 0.005;          /* metres between two layers, enough for bent knees */
const double REACH = 0.045;        /* wide trouser legs stand this far off a boot */
const double BULGE = 0.012;        /* the most a body sticks out of clothes made for it */
const double OPENING = 0.05;       /* so far in from a hem one still sees skin */
const double CELL = 0.03;
const double SIDEWAYS = 0.004;     /* beside the edge of a strap is not outside of it */
const double SLANT = 0.4;          /* but over a fold a point is beside both of its faces, the more the higher */
const double SHRED = 0.05;         /* of the faces of the piece it was cut from */
const double THREAD = 0.004;       /* metres wide; locks of the published styles begin at 6 mm */
const int    PASSES = 3;           /* a turned-down cuff lies over the shaft it belongs to */

struct Triangle { V3 a, b, c, normal; };

enum class Side { BESIDE, UNDER, OUTSIDE };

/* The point of a triangle's plane under `p`, moved into the triangle. */
V3 nearest_on(const Triangle &t, V3 p) {
    const V3 ab = sub(t.b, t.a), ac = sub(t.c, t.a), ap = sub(p, t.a);
    const double d00 = dot(ab, ab), d01 = dot(ab, ac), d11 = dot(ac, ac), d20 = dot(ap, ab), d21 = dot(ap, ac);
    const double all = std::max(1e-18, d00 * d11 - d01 * d01);
    double v = std::max(0.0, (d11 * d20 - d01 * d21) / all), w = std::max(0.0, (d00 * d21 - d01 * d20) / all);
    const double sum = std::max(1.0, v + w);
    v /= sum;
    w /= sum;
    return add(t.a, add(mul(ab, v), mul(ac, w)));
}

class Surface {
public:
    Surface(const Sheet &sheet, double reach) : reach_(reach) {
        for (const Quad &q : sheet.quads) {
            add_triangle(sheet.points[q.v[0]], sheet.points[q.v[1]], sheet.points[q.v[2]]);
            if (q.v[2] != q.v[3]) add_triangle(sheet.points[q.v[0]], sheet.points[q.v[2]], sheet.points[q.v[3]]);
        }
    }

    /* Where `p` lies, and for OUTSIDE how far it has to go to lie below. A lining
     * faces the other way than the cloth under it and does not count. */
    Side side(V3 p, V3 outward, V3 *move) const {
        double best = reach_;
        Side found = Side::BESIDE;
        for_near(p, [&](const Triangle &t) {
            if (dot(t.normal, outward) < 0.3) return;
            const V3 off = sub(p, nearest_on(t, p));
            const double out = dot(off, t.normal);
            if (std::fabs(out) >= best || length(sub(off, mul(t.normal, out))) > SIDEWAYS + SLANT * std::fabs(out)) return;
            best = std::fabs(out);
            found = out > -GAP + 1e-6 ? Side::OUTSIDE : Side::UNDER;
            *move = mul(t.normal, -GAP - out);
        });
        return found;
    }

private:
    static int cell(double v) { return int(std::floor(v / CELL)); }
    static int64_t key(int x, int y, int z) { return (int64_t(x) + 4096) << 40 | (int64_t(y) + 4096) << 20 | (int64_t(z) + 4096); }

    void add_triangle(V3 a, V3 b, V3 c) {
        const V3 n = cross(sub(b, a), sub(c, a));
        if (length(n) <= 0) return;
        const V3 lo = v3(std::min({ a.x, b.x, c.x }), std::min({ a.y, b.y, c.y }), std::min({ a.z, b.z, c.z }));
        const V3 hi = v3(std::max({ a.x, b.x, c.x }), std::max({ a.y, b.y, c.y }), std::max({ a.z, b.z, c.z }));
        for (int x = cell(lo.x); x <= cell(hi.x); ++x)
            for (int y = cell(lo.y); y <= cell(hi.y); ++y)
                for (int z = cell(lo.z); z <= cell(hi.z); ++z) cells_[key(x, y, z)].push_back(uint32_t(all_.size()));
        all_.push_back({ a, b, c, normalise(n) });
    }

    template <class F> void for_near(V3 p, F &&visit) const {
        const int reach = int(std::ceil(reach_ / CELL));
        for (int x = -reach; x <= reach; ++x)
            for (int y = -reach; y <= reach; ++y)
                for (int z = -reach; z <= reach; ++z) {
                    const auto found = cells_.find(key(cell(p.x) + x, cell(p.y) + y, cell(p.z) + z));
                    if (found != cells_.end()) for (uint32_t t : found->second) visit(all_[t]);
                }
    }

    double reach_;
    std::vector<Triangle> all_;
    std::unordered_map<int64_t, std::vector<uint32_t>> cells_;
};

V3 outward_at(const Anchor &a, const std::vector<V3> &skin) {
    V3 sum = v3(0, 0, 0);
    for (size_t k = 0; k < 3; ++k) sum = add(sum, mul(skin[a.point[k]], std::max(0.0f, a.share[k])));
    return length(sum) > 0 ? normalise(sum) : v3(0, 1, 0);
}

/* Gives back which of the points that `may` lie under or have been moved there. */
template <class May> std::vector<uint8_t> move_under(const Surface &surface, const std::vector<V3> &skin, Sheet *inner, const May &may) {
    std::vector<uint8_t> under(inner->points.size(), 0);     /* bytes: threads write side by side */
    daipar::for_rows(int(inner->points.size()), [&](int i) {
        if (!may(size_t(i))) return;
        V3 &p = inner->points[size_t(i)], move;
        const V3 outward = outward_at(inner->anchors[size_t(i)], skin);
        Side side = surface.side(p, outward, &move);
        under[size_t(i)] = side != Side::BESIDE;
        for (int pass = 0; pass < PASSES && side == Side::OUTSIDE; ++pass) {
            p = add(p, move);
            side = surface.side(p, outward, &move);
        }
    }, 64);
    return under;
}

void bury(const Sheet &outer, const std::vector<uint8_t> &under, Sheet *inner) {
    if (!outer.opaque) return;
    inner->buried.resize(inner->points.size(), false);
    for (size_t i = 0; i < under.size(); ++i) if (under[i]) inner->buried[i] = true;
}

/* A lined collar has no open edge, but whatever stands around a neck is open above. */
bool on_neck(const Rig &rig, size_t point) {
    const Weights held = rig.weights(rig.grips[point]);
    const std::string &name = rig.skeleton.joints[held.joint[0]].name;
    return name == "neck" || name == "head" || name == "jaw";
}

std::vector<uint8_t> near_opening(const Sheet &outer, const std::vector<V3> &points) {
    const std::vector<V3> ends = open_ends(outer.points, outer.quads);
    std::vector<uint8_t> out(points.size(), 0);
    daipar::for_rows(int(points.size()), [&](int i) {
        out[size_t(i)] = std::any_of(ends.begin(), ends.end(), [&](const V3 &e) { return length(sub(points[size_t(i)], e)) < OPENING; });
    }, 256);
    return out;
}

/* Which piece each point belongs to; pieces are what faces hold together. */
class Pieces {
public:
    explicit Pieces(const Sheet &sheet) : parent_(sheet.points.size()), faces_(sheet.points.size(), 0) {
        for (size_t i = 0; i < parent_.size(); ++i) parent_[i] = i;
        for (const Quad &q : sheet.quads) for (uint16_t p : q.v) parent_[of(p)] = of(q.v[0]);
        for (const Quad &q : sheet.quads) ++faces_[of(q.v[0])];
    }
    size_t faces(size_t point) { return faces_[of(point)]; }
    /* The point that stands for its piece. */
    size_t of(size_t p) {
        while (parent_[p] != p) p = parent_[p] = parent_[parent_[p]];
        return p;
    }

private:
    std::vector<size_t> parent_, faces_;
};

} // namespace

void press_in(const Sheet &outer, const Body &wearer, const std::vector<V3> &skin, Sheet *body) {
    /* a double chin lies on the collar, not in it */
    const std::vector<uint8_t> open = near_opening(outer, body->points);
    const auto neck = [&](size_t i) { return on_neck(wearer.rig, i); };
    move_under(Surface(outer, BULGE), skin, body, [&](size_t i) { return open[i] && !neck(i); });
    bury(outer, move_under(Surface(outer, REACH), skin, body, [&](size_t i) { return !open[i] && !neck(i); }), body);
}

std::vector<bool> well_covered(const std::vector<bool> &covered, const std::vector<V3> &points, double margin) {
    std::vector<V3> bare;
    for (size_t i = 0; i < points.size(); ++i) if (!covered[i]) bare.push_back(points[i]);
    std::vector<uint8_t> deep(points.size(), 0);
    daipar::for_rows(int(points.size()), [&](int i) {
        const V3 &p = points[size_t(i)];
        deep[size_t(i)] = covered[size_t(i)] &&
            std::none_of(bare.begin(), bare.end(), [&](const V3 &b) { return length(sub(p, b)) < margin; });
    }, 64);
    return std::vector<bool>(deep.begin(), deep.end());
}

void drop_buried(Sheet *sheet) {
    if (sheet->buried.empty()) return;
    const std::vector<bool> deep = well_covered(sheet->buried, sheet->points, sheet->sight);
    sheet->quads.erase(std::remove_if(sheet->quads.begin(), sheet->quads.end(), [&](const Quad &q) {
        return std::all_of(q.v.begin(), q.v.end(), [&](uint16_t p) { return deep[p]; });
    }), sheet->quads.end());
}

void drop_shreds(const Sheet &whole, Sheet *cut) {
    Pieces before(whole), after(*cut);
    cut->quads.erase(std::remove_if(cut->quads.begin(), cut->quads.end(), [&](const Quad &q) {
        return double(after.faces(q.v[0])) < SHRED * double(before.faces(q.v[0]));
    }), cut->quads.end());
}

void drop_threads(Sheet *hair) {
    const std::vector<V3> &at = hair->points;
    Pieces pieces(*hair);
    std::vector<double> doubled(at.size(), 0), rim(at.size(), 0);      /* of each piece: twice its area, its outline */
    for (const Quad &q : hair->quads)
        doubled[pieces.of(q.v[0])] += length(cross(sub(at[q.v[2]], at[q.v[0]]), sub(at[q.v[3]], at[q.v[1]])));
    for (const auto &edge : open_edges(hair->quads)) rim[pieces.of(edge.first)] += length(sub(at[edge.first], at[edge.second]));
    hair->quads.erase(std::remove_if(hair->quads.begin(), hair->quads.end(), [&](const Quad &q) {
        const size_t piece = pieces.of(q.v[0]);
        return doubled[piece] < THREAD * rim[piece];
    }), hair->quads.end());
}

} // namespace daihuman
