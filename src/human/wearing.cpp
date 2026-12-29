#include "wearing.hpp"

#include "../dai_parallel.hpp"
#include "../modelling/bvh.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace daihuman {

using namespace daimodel;

namespace {

const double GAP = 0.007;          /* metres between two layers, enough for bent knees */
const double LIFT = 0.01;          /* and between a shoe and the hem over it: ankles bend sharper */
const double ROOM = 0.011;         /* metres off the skin that leave space for one layer more */
const double RIM = 0.015;          /* so close beside a rim a layer already goes into it */
const double SHOE_SIGHT = 0.025;   /* metres one sees a shoe under a hem; further up its bend shows through */
const double SKIRT = 0.3;          /* a skirt stands off so far */
const double REACH = 0.1;          /* a flared hem stands this far off; one can look under what is wider */

/* The line from the bone that holds a point through the point. */
struct Line { V3 from, way; double far; };

V3 nearest_between(V3 a, V3 b, V3 p) {
    const V3 ab = sub(b, a);
    return add(a, mul(ab, std::max(0.0, std::min(1.0, dot(sub(p, a), ab) / std::max(1e-12, dot(ab, ab))))));
}

/* The nearest point on the bones that start in a joint. */
V3 on_bones(const Rig &rig, size_t joint, V3 p) {
    V3 best = rig.published[joint];
    for (size_t j = 0; j < rig.published.size(); ++j) {
        if (rig.skeleton.joints[j].parent != int(joint)) continue;
        const V3 there = nearest_between(rig.published[joint], rig.published[j], p);
        if (length(sub(p, there)) < length(sub(p, best))) best = there;
    }
    return best;
}

/* The middle of a skirt hangs on both thighs, so its line starts between them. */
Line line_to(const Rig &rig, const Grip &grip, V3 p) {
    const Weights held = rig.weights(grip);
    V3 from = v3(0, 0, 0);
    for (size_t k = 0; k < 4; ++k)
        if (held.weight[k] > 0) from = add(from, mul(on_bones(rig, held.joint[k], p), held.weight[k]));
    const V3 way = sub(p, from);
    const double far = length(way);
    return { from, far > 0 ? mul(way, 1 / far) : v3(0, 1, 0), far };
}

TriMesh solid(const Sheet &sheet) {
    TriMesh out;
    out.pos = sheet.points;
    for (const Quad &q : sheet.quads) {
        out.idx.insert(out.idx.end(), { q.v[0], q.v[1], q.v[2] });
        if (q.v[2] != q.v[3]) out.idx.insert(out.idx.end(), { q.v[0], q.v[2], q.v[3] });
    }
    return out;
}

Grip grip_at(const Sheet &sheet, const TriMesh &mesh, const Hit &hit) {
    const uint32_t *corner = &mesh.idx[size_t(hit.triangle) * 3];
    return mixed({ { &sheet.grips[corner[0]], &sheet.grips[corner[1]], &sheet.grips[corner[2]] } },
                 { { float(1 - hit.u - hit.v), float(hit.u), float(hit.v) } });
}

/* Tries the line, then a little beside it on all four sides. */
template <class Test> bool on_or_beside(const Line &line, const Test &test) {
    const V3 up = std::fabs(line.way.y) < 0.9 ? v3(0, 1, 0) : v3(1, 0, 0);
    const V3 a = mul(normalise(cross(line.way, up)), RIM), b = cross(line.way, a);
    const V3 beside[] = { v3(0, 0, 0), a, b, mul(a, -1), mul(b, -1) };
    return std::any_of(std::begin(beside), std::end(beside), [&](V3 by) { return test(add(line.from, by)); });
}

bool first_hit(const Bvh &surface, const Line &line, Hit *hit) {
    return on_or_beside(line, [&](V3 from) { return surface.ray(from, line.way, line.far + REACH, hit) && hit->t > line.far - REACH; });
}

/* The last crossing on the way out: a shoe has a tongue behind its laces. */
bool last_hit(const Bvh &surface, const Line &line, Hit *hit) {
    const double STEP = 1e-5, end = line.far + REACH;
    return on_or_beside(line, [&](V3 from) {
        double gone = 0;
        Hit next;
        while (gone < end && surface.ray(add(from, mul(line.way, gone)), line.way, end - gone, &next)) {
            *hit = next;
            hit->t = gone + next.t;
            gone = hit->t + STEP;
        }
        return gone > 0;
    });
}

/* -1 right, 1 left, 0 neither. */
int side_of(const Rig &rig, const Grip &grip) {
    const std::string &name = rig.skeleton.joints[rig.weights(grip).joint[0]].name;
    const std::string end = name.size() > 2 ? name.substr(name.size() - 2) : "";
    return end == "_l" ? 1 : end == "_r" ? -1 : 0;
}

/* A hem on an instep goes with the foot, however far the toes bend. */
Grip off_the_toes(const Rig &rig, Grip grip) {
    for (auto &b : grip.bones) {
        const std::string &name = rig.bones[b.first];
        if (name.compare(0, 3, "toe") != 0) continue;
        const auto foot = std::find(rig.bones.begin(), rig.bones.end(), std::string("foot") + name.substr(name.size() - 2));
        if (foot != rig.bones.end()) b.first = uint16_t(foot - rig.bones.begin());
    }
    return grip;
}

/* Lifts the soft `outer` over what is stiff below it. */
void drape(const Rig &rig, const Sheet &inner, Sheet *outer) {
    const TriMesh mesh = solid(inner);
    const Bvh surface(mesh);
    daipar::for_rows(int(outer->points.size()), [&](int i) {
        V3 &p = outer->points[size_t(i)];
        const Line line = line_to(rig, outer->grips[size_t(i)], p);
        Hit hit;
        if (!last_hit(surface, line, &hit)) return;
        if (hit.t + LIFT > line.far) p = add(line.from, mul(line.way, hit.t + LIFT));
        outer->grips[size_t(i)] = off_the_toes(rig, grip_at(inner, mesh, hit));
    }, 64);
}

/* A tight `outer` would press what lies under it into the skin: it widens there. */
void make_room(const Body &wearer, const Sheet &inner, Sheet *outer) {
    const TriMesh mesh = solid(inner);
    const Bvh surface(mesh);
    daipar::for_rows(int(outer->points.size()), [&](int i) {
        V3 &p = outer->points[size_t(i)];
        const Anchor &a = outer->anchors[size_t(i)];
        const Line line = line_to(wearer.rig, outer->grips[size_t(i)], p);
        V3 skin = v3(0, 0, 0);
        for (size_t k = 0; k < 3; ++k) skin = add(skin, mul(wearer.points[a.point[k]], a.share[k]));
        const double wanted = dot(sub(skin, line.from), line.way) + ROOM;
        Hit hit;
        /* a skirt hangs on a form far off the legs: that is no skin */
        if (line.far >= wanted || wanted - line.far > ROOM || !last_hit(surface, line, &hit)) return;
        p = add(line.from, mul(line.way, wanted));
    }, 64);
}

/* What a layer over it does to a point. */
enum class Under : uint8_t { NO, YES, SKIRT };           /* a skirt is open below: nobody is undressed there */

/* The crotch has cloth in front and behind, though none on the line from its bone. */
bool in_skirt(const Bvh &surface, V3 p) {
    return surface.occluded(p, v3(0, 0, 1), SKIRT) && surface.occluded(p, v3(0, 0, -1), SKIRT);
}

Under tuck_point(const Rig &rig, const Sheet &outer, const TriMesh &mesh, const Bvh &surface, bool gives_way, V3 *p, Grip *grip) {
    const Line line = line_to(rig, *grip, *p);
    Hit hit;
    if (!first_hit(surface, line, &hit)) return in_skirt(surface, *p) ? Under::SKIRT : Under::NO;
    if (gives_way && hit.t - GAP < line.far) *p = add(line.from, mul(line.way, std::max(0.0, hit.t - GAP)));
    const Grip there = grip_at(outer, mesh, hit);
    if (side_of(rig, *grip) * side_of(rig, there) >= 0) *grip = there;       /* not with the skirt over the other leg */
    return Under::YES;
}

/* Buries `inner` under `outer`; what does not give way stays where it is. */
void tuck(const Rig &rig, const Sheet &outer, bool gives_way, Sheet *inner) {
    const TriMesh mesh = solid(outer);
    const Bvh surface(mesh);
    std::vector<Under> under(inner->points.size(), Under::NO);
    daipar::for_rows(int(under.size()), [&](int i) {
        under[size_t(i)] = tuck_point(rig, outer, mesh, surface, gives_way, &inner->points[size_t(i)], &inner->grips[size_t(i)]);
    }, 64);
    if (inner->stiff) inner->sight = SHOE_SIGHT;
    if (!outer.opaque || std::count(under.begin(), under.end(), Under::SKIRT)) return;
    inner->buried.resize(under.size(), false);
    for (size_t i = 0; i < under.size(); ++i) if (under[i] == Under::YES) inner->buried[i] = true;
}

} // namespace

void wear_over(const Body &wearer, Sheet *outer, Sheet *inner) {
    const bool lifts = inner->stiff && !outer->stiff;
    if (lifts) drape(wearer.rig, *inner, outer);
    else make_room(wearer, *inner, outer);
    tuck(wearer.rig, *outer, !lifts, inner);
}

} // namespace daihuman
