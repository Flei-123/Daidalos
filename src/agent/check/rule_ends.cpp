// A rail or pipe that simply vanishes in a wall: a bare end at its face, or a
// stretch of a bent one inside it, without a flange or bracket there. Only round
// things count; square trim strips are let into walls on purpose.
#include "rules.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace daicheck {

using daimodel::add;
using daimodel::dot;
using daimodel::length;
using daimodel::mul;
using daimodel::sub;
using daiblock::v3;

namespace {

const double LEAST_SLENDER = 8;            // length over thickness
const double LEAST_LENGTH = 0.4, THICKEST = 0.12;
const double AT_WALL = 0.02, MOUNT_REACH = 0.03;
const double WALL_AREA = 0.6;              // m2 a body needs to count as a wall
const double FLANGE = 1.5;                 // a mount is this much wider than the tube
const double THINNEST = 0.016;             // below it are bars of gratings, not rails
const double MOST_BROAD = 0.75;            // share of surface in four directions; boxes have more
const double LEAST_BURIED = 0.01;
const size_t LEAST_BURIED_POINTS = 6;
const double WALL_BEYOND = 0.2;            // a wall goes on above and below the end

struct Tube {
    V3 ends[2], axis;
    double radius = 0;
};

// The longest direction of the vertices, by power iteration on their spread.
V3 main_axis(const std::vector<V3> &points, V3 mean) {
    V3 axis = v3(0.6, 0.5, 0.62);
    for (int i = 0; i < 32; ++i) {
        V3 next = v3(0, 0, 0);
        for (const V3 &p : points) {
            const V3 d = sub(p, mean);
            next = add(next, mul(d, dot(d, axis)));
        }
        axis = daimodel::normalise(next);
    }
    return axis;
}

bool tube_of(const Solid &s, Tube *out) {
    const std::vector<V3> &points = s.mesh().pos;
    V3 mean = v3(0, 0, 0);
    for (const V3 &p : points) mean = add(mean, p);
    mean = mul(mean, 1.0 / points.size());
    out->axis = main_axis(points, mean);
    double lo = 0, hi = 0;
    for (const V3 &p : points) {
        const V3 d = sub(p, mean);
        const double t = dot(d, out->axis);
        lo = std::min(lo, t);
        hi = std::max(hi, t);
        out->radius = std::max(out->radius, length(sub(d, mul(out->axis, t))));
    }
    out->ends[0] = add(mean, mul(out->axis, lo));
    out->ends[1] = add(mean, mul(out->axis, hi));
    const double thick = 2 * out->radius;
    return hi - lo >= LEAST_LENGTH && thick >= THINNEST && thick <= THICKEST && hi - lo >= LEAST_SLENDER * thick;
}

// The wall an end stops at or in, facing along the tube; floors do not count.
bool meets_wall(const Solid &wall, const Tube &tube, V3 end) {
    Bounds here;
    here.take(end);
    if (wall.area() < WALL_AREA || !wall.bounds().meets(here, AT_WALL)) return false;
    if (wall.bounds().lo.y > end.y - WALL_BEYOND || wall.bounds().hi.y < end.y + WALL_BEYOND) return false;
    if (!wall.inside(end) && wall.distance(end, 1) > AT_WALL) return false;
    const V3 face = wall.nearest_normal(end);
    return std::fabs(face.y) < 0.3 && std::fabs(dot(face, tube.axis)) > 0.5;
}

// A flange, a bracket, or the next piece of rail at this end.
bool is_mounted(const std::vector<std::pair<const Thing *, const Solid *>> &all, const Solid *self,
                const Solid *wall, const Tube &tube, V3 end) {
    Bounds here;
    here.take(end);
    for (const auto &[thing, s] : all) {
        if (s == self || s == wall || !s->bounds().meets(here, MOUNT_REACH) || s->area() >= WALL_AREA) continue;
        if (s->distance(end, 1) > tube.radius + MOUNT_REACH) continue;
        const V3 size = s->bounds().size();
        if (std::max({ size.x, size.y, size.z }) >= FLANGE * 2 * tube.radius) return true;
    }
    return false;
}

// Boxes keep their surface in a few directions, a round bar spreads it.
bool is_round(const Solid &s) {
    std::map<std::tuple<int, int, int>, double> by_way;
    double total = 0, volume = 0;
    const TriMesh &m = s.mesh();
    for (size_t t = 0; t < m.triangle_count(); ++t) {
        const V3 &a = m.pos[m.idx[t * 3]], &b = m.pos[m.idx[t * 3 + 1]], &c = m.pos[m.idx[t * 3 + 2]];
        const V3 n = daimodel::cross(sub(b, a), sub(c, a));
        const double area = 0.5 * length(n);
        if (area <= 0) continue;
        const V3 way = daimodel::normalise(n);
        by_way[{ (int)std::lround(way.x * 4), (int)std::lround(way.y * 4), (int)std::lround(way.z * 4) }] += area;
        total += area;
        volume += dot(a, daimodel::cross(b, c)) / 6;
    }
    std::vector<double> areas;
    for (const auto &w : by_way) areas.push_back(w.second);
    std::sort(areas.rbegin(), areas.rend());
    double broad = 0;
    for (size_t i = 0; i < areas.size() && i < 4; ++i) broad += areas[i];
    // Twice volume over surface of a round bar is its radius.
    const double radius = total > 0 ? 2 * std::fabs(volume) / total : 0;
    const V3 size = s.bounds().size();
    return radius >= THINNEST / 2 && radius <= THICKEST / 2 && broad < MOST_BROAD * total &&
           std::max({ size.x, size.y, size.z }) >= LEAST_LENGTH;
}

struct Buried {
    size_t count = 0;
    Bounds where;
    double depth = 0;
};

// The vertices of a bar that are inside a wall, behind an upright face.
Buried buried_in(const Solid &wall, const Solid &bar) {
    Buried out;
    Bounds reach = wall.bounds();
    if (wall.area() < WALL_AREA || !reach.meets(bar.bounds(), 0)) return out;
    for (const V3 &p : bar.mesh().pos) {
        if (!wall.inside(p)) continue;
        const double depth = wall.distance(p, 1);
        if (depth < LEAST_BURIED || std::fabs(wall.nearest_normal(p).y) > 0.3) continue;
        ++out.count;
        out.depth = std::max(out.depth, depth);
        out.where.take(p);
    }
    return out;
}

bool mounted_at(const std::vector<std::pair<const Thing *, const Solid *>> &all, const Solid *self,
                const Solid *wall, const Bounds &where) {
    for (const auto &[thing, s] : all) {
        if (s == self || s == wall || s->area() >= WALL_AREA || !s->bounds().meets(where, MOUNT_REACH)) continue;
        const V3 size = s->bounds().size();
        // A plate or bracket: wide in two directions.
        double sides[3] = { size.x, size.y, size.z };
        std::sort(sides, sides + 3);
        if (sides[1] >= FLANGE * THICKEST / 2 && sides[2] < LEAST_LENGTH) return true;
    }
    return false;
}

}  // namespace

void find_bare_ends(const World &world, std::vector<Finding> *out) {
    std::vector<std::pair<const Thing *, const Solid *>> all;
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids) all.push_back({ &thing, s.get() });
    // Roundness walks every triangle: asked once per body.
    std::vector<bool> round;
    for (const auto &[thing, solid] : all) round.push_back(is_round(*solid));
    for (size_t i = 0; i < all.size(); ++i) {
        const auto &[thing, solid] = all[i];
        if (!round[i]) continue;
        bool reported = false;
        for (size_t j = 0; j < all.size(); ++j) {
            const auto &[other, wall] = all[j];
            // Parts of one node are built together: a leg in its frame is meant.
            if (other == thing || round[j]) continue;
            const Buried b = buried_in(*wall, *solid);
            // Posts and bolts sit wholly or barely in something; a rail goes in with a stretch.
            if (b.count < LEAST_BURIED_POINTS || b.count * 2 > solid->mesh().pos.size() ||
                mounted_at(all, solid, wall, b.where)) continue;
            Finding f;
            f.kind = "bare_end";
            f.node = thing->name;
            f.other = other->name;
            f.place = b.where;
            f.depth = b.depth;
            f.score = score::BARE_END + std::min(99.0, b.depth * 100);
            f.toward = v3(0.4, 0.6, 0.7);
            f.message = "a rail of '" + f.node + "' runs into the wall '" + f.other +
                        "' without a mount: stop it at the face with a flange or bend it down";
            out->push_back(std::move(f));
            reported = true;
            break;
        }
        Tube tube;
        if (reported || !tube_of(*solid, &tube) || std::fabs(tube.axis.y) > 0.75) continue;
        for (const V3 &end : tube.ends)
            for (const auto &[other, wall] : all) {
                if (other == thing || !meets_wall(*wall, tube, end)) continue;
                if (is_mounted(all, solid, wall, tube, end)) break;
                Finding f;
                f.kind = "bare_end";
                f.node = thing->name;
                f.other = other->name;
                f.place.take(end);
                f.depth = wall->inside(end) ? wall->distance(end, 1) : 0;
                f.score = score::BARE_END + tube.radius * 100;
                const bool first = &end == &tube.ends[0];
                f.toward = mul(tube.axis, first ? 1 : -1);
                f.message = "a tube of '" + f.node + "' ends in the wall '" + f.other +
                            "' without a mount: stop it at the face with a flange or bend it down";
                out->push_back(std::move(f));
                break;
            }
    }
}

}  // namespace daicheck
