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
const double CELL = 0.03;
const double SIDEWAYS = 0.004;     /* beside the edge of a strap is not outside of it */
const double SLANT = 0.4;          /* but over a fold a point is beside both of its faces, the more the higher */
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
    explicit Surface(const Sheet &sheet) {
        for (const Quad &q : sheet.quads) {
            add_triangle(sheet.points[q.v[0]], sheet.points[q.v[1]], sheet.points[q.v[2]]);
            if (q.v[2] != q.v[3]) add_triangle(sheet.points[q.v[0]], sheet.points[q.v[2]], sheet.points[q.v[3]]);
        }
    }

    /* Where `p` lies, and for OUTSIDE how far it has to go to lie below. A lining
     * faces the other way than the cloth under it and does not count. */
    Side side(V3 p, V3 outward, V3 *move) const {
        double best = REACH;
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
        const int reach = int(std::ceil(REACH / CELL));
        for (int x = -reach; x <= reach; ++x)
            for (int y = -reach; y <= reach; ++y)
                for (int z = -reach; z <= reach; ++z) {
                    const auto found = cells_.find(key(cell(p.x) + x, cell(p.y) + y, cell(p.z) + z));
                    if (found != cells_.end()) for (uint32_t t : found->second) visit(all_[t]);
                }
    }

    std::vector<Triangle> all_;
    std::unordered_map<int64_t, std::vector<uint32_t>> cells_;
};

V3 outward_at(const Anchor &a, const std::vector<V3> &skin) {
    V3 sum = v3(0, 0, 0);
    for (size_t k = 0; k < 3; ++k) sum = add(sum, mul(skin[a.point[k]], std::max(0.0f, a.share[k])));
    return length(sum) > 0 ? normalise(sum) : v3(0, 1, 0);
}

} // namespace

void tuck(const Sheet &outer, const std::vector<V3> &skin, Sheet *inner) {
    const Surface surface(outer);
    std::vector<uint8_t> under(inner->points.size(), 0);     /* bytes: threads write side by side */
    daipar::for_rows(int(inner->points.size()), [&](int i) {
        V3 &p = inner->points[size_t(i)], move;
        const V3 outward = outward_at(inner->anchors[size_t(i)], skin);
        Side side = surface.side(p, outward, &move);
        under[size_t(i)] = side != Side::BESIDE;
        for (int pass = 0; pass < PASSES && side == Side::OUTSIDE; ++pass) {
            p = add(p, move);
            side = surface.side(p, outward, &move);
        }
    }, 64);
    if (!outer.opaque) return;
    inner->buried.resize(inner->points.size(), false);
    for (size_t i = 0; i < under.size(); ++i) if (under[i]) inner->buried[i] = true;
}

void drop_buried(Sheet *sheet) {
    if (sheet->buried.empty()) return;
    std::vector<bool> seam(sheet->points.size(), false);
    for (const Quad &q : sheet->quads)
        if (std::any_of(q.v.begin(), q.v.end(), [&](uint16_t p) { return !sheet->buried[p]; }))
            for (uint16_t p : q.v) seam[p] = true;
    sheet->quads.erase(std::remove_if(sheet->quads.begin(), sheet->quads.end(), [&](const Quad &q) {
        return std::none_of(q.v.begin(), q.v.end(), [&](uint16_t p) { return seam[p]; });
    }), sheet->quads.end());
}

} // namespace daihuman
