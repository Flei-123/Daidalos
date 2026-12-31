#include "body.hpp"

#include <algorithm>
#include <map>

namespace daicad {

bool bounds(const Body &body, V3 *low, V3 *high) {
    V3 lo = v3(1e300, 1e300, 1e300), hi = v3(-1e300, -1e300, -1e300);
    for (const daiblock::Poly &p : body.polys)
        for (const V3 &v : p.pts) {
            lo = v3(std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z));
            hi = v3(std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z));
        }
    if (body.polys.empty()) return false;
    *low = lo;
    *high = hi;
    return true;
}

namespace {

const double NEAR_MARGIN = 1e-3;

/* The polygons that reach into the box of `other` - only they can be changed by it. */
void part_by_reach(const Body &body, const Body &other, Body &within, Body &beyond) {
    V3 low, high;
    bounds(other, &low, &high);
    for (const daiblock::Poly &p : body.polys) {
        Body one;
        one.polys.push_back(p);
        V3 a, b;
        bounds(one, &a, &b);
        const bool apart = a.x > high.x + NEAR_MARGIN || b.x < low.x - NEAR_MARGIN || a.y > high.y + NEAR_MARGIN ||
                           b.y < low.y - NEAR_MARGIN || a.z > high.z + NEAR_MARGIN || b.z < low.z - NEAR_MARGIN;
        (apart ? beyond : within).polys.push_back(p);
    }
}

std::vector<daiblock::Poly> flipped(const std::vector<daiblock::Poly> &polys) {
    Body b;
    b.polys = polys;
    daiblock::flip(b);
    return b.polys;
}

/* The blockout boolean, except that what lies clear of the tool is left alone
 * instead of being sliced by the planes of its faces: that keeps a plate with many
 * holes from shattering. */
void add_or_cut(Body &into, const Body &tool, bool cut) {
    Body within, beyond;
    part_by_reach(into, tool, within, beyond);
    daiblock::detail::Bsp a, b;
    const int ar = a.make(), br = b.make();
    a.build(ar, cut ? flipped(into.polys) : into.polys);
    b.build(br, tool.polys);
    std::vector<daiblock::Poly> kept = b.clip(br, cut ? flipped(within.polys) : within.polys);
    if (cut) kept = flipped(kept);
    /* The tool's side, clipped twice so faces both share are not kept twice. */
    const std::vector<daiblock::Poly> added = a.clip(ar, flipped(a.clip(ar, tool.polys)));
    into.polys = beyond.polys;
    into.polys.insert(into.polys.end(), kept.begin(), kept.end());
    const std::vector<daiblock::Poly> turned = cut ? added : flipped(added);
    into.polys.insert(into.polys.end(), turned.begin(), turned.end());
    daiblock::detail::seal(into.polys);
}

}  // namespace

void combine(Body &into, const Body &tool, Combine how) {
    if (into.polys.empty() || tool.polys.empty()) {
        if (how == Combine::ADD && into.polys.empty()) into = tool;
        if (how == Combine::INTERSECT) into.polys.clear();
        return;
    }
    if (how == Combine::INTERSECT) into = daiblock::csg(into, tool, daiblock::OP_INTERSECT);
    else add_or_cut(into, tool, how == Combine::CUT);
}

void gather(Body &into, const Body &more) {
    V3 a0, a1, b0, b1;
    const double gap = 1e-3;
    const bool apart = !bounds(into, &a0, &a1) || !bounds(more, &b0, &b1) ||
                       a0.x > b1.x + gap || b0.x > a1.x + gap || a0.y > b1.y + gap || b0.y > a1.y + gap ||
                       a0.z > b1.z + gap || b0.z > a1.z + gap;
    if (apart) into.polys.insert(into.polys.end(), more.polys.begin(), more.polys.end());
    else combine(into, more, Combine::ADD);
}

void move_body(Body &body, const Rigid &by, SurfaceTable &table) {
    std::map<int, int> renamed;
    for (daiblock::Poly &p : body.polys) {
        for (V3 &v : p.pts) v = by.point(v);
        p.normal = by.direction(p.normal);
        const auto known = renamed.find(p.tag);
        if (known != renamed.end()) { p.tag = known->second; continue; }
        const Surface s = moved(table.surface(table.surface_of(p.tag)), by);
        /* Only halves of a torus have to stay apart; their old tag says which. */
        const int fresh = table.tag(s, s.kind == Surface::TORUS ? p.tag : 0);
        renamed[p.tag] = fresh;
        p.tag = fresh;
    }
}

double signed_volume(const Body &body) {
    double sum = 0;
    for (const daiblock::Poly &p : body.polys)
        for (size_t i = 1; i + 1 < p.pts.size(); ++i) sum += dot(p.pts[0], cross(p.pts[i], p.pts[i + 1]));
    return sum / 6;
}

void turn_inside_out(Body &body) { daiblock::flip(body); }

}  // namespace daicad
