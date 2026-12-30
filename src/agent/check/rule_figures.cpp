// Limbs of a posed figure that go through furniture. Light contact (a seat that
// gives, a hand on an armrest) stays below the depth that counts.
#include "rules.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace daicheck {

using daiblock::v3;

namespace {

const double LEAST_DEPTH = 0.065;          // a soft seat gives about this much
const size_t LEAST_POINTS = 12;
const double FARTHEST = 2.0;

struct Way {
    const char *name;
    double x, y, z;
};
const Way WAYS[] = { { "+x", 1, 0, 0 }, { "-x", -1, 0, 0 }, { "+y (up)", 0, 1, 0 },
                     { "+z", 0, 0, 1 }, { "-z", 0, 0, -1 } };

double percentile(std::vector<double> &values) {
    if (values.empty()) return 0;
    std::sort(values.begin(), values.end());
    return values[values.size() * 9 / 10];
}

struct Sunk {
    std::vector<V3> points;
    std::vector<const Solid *> solids;     // the body each point is in
    std::set<std::string> limbs;
    double depth = 0;
};

// The points of one limb inside one thing, counted only when they go deep.
void add_limb(const Limb &limb, const Thing &thing, Sunk *out) {
    std::vector<V3> points;
    std::vector<const Solid *> solids;
    std::vector<double> depths;
    for (const V3 &p : limb.points)
        for (const auto &s : thing.solids) {
            if (!s->inside(p)) continue;
            points.push_back(p);
            solids.push_back(s.get());
            depths.push_back(s->distance(p, 1));
            break;
        }
    if (points.size() < LEAST_POINTS) return;
    const double depth = percentile(depths);
    if (depth < LEAST_DEPTH) return;
    out->points.insert(out->points.end(), points.begin(), points.end());
    out->solids.insert(out->solids.end(), solids.begin(), solids.end());
    out->limbs.insert(limb.joint);
    out->depth = std::max(out->depth, depth);
}

// The direction that frees the sunk points with the shortest move.
const Way &way_out(const Sunk &sunk, double *needed) {
    const Way *best = &WAYS[0];
    *needed = FARTHEST;
    for (const Way &way : WAYS) {
        std::vector<double> distances;
        for (size_t i = 0; i < sunk.points.size(); ++i)
            distances.push_back(sunk.solids[i]->bvh().way_out(sunk.points[i], v3(way.x, way.y, way.z), FARTHEST));
        const double d = percentile(distances);
        if (d < *needed) { *needed = d; best = &way; }
    }
    return *best;
}

std::string joined(const std::set<std::string> &names) {
    std::string out;
    for (const std::string &n : names) out += (out.empty() ? "" : ", ") + n;
    return out;
}

}  // namespace

void find_figures_in_things(const World &world, std::vector<Finding> *out) {
    for (const Thing &figure : world.things) {
        if (figure.limbs.empty()) continue;
        for (const Thing &thing : world.things) {
            if (&thing == &figure || !thing.limbs.empty() || !thing.bounds.meets(figure.bounds, 0)) continue;
            Sunk sunk;
            for (const Limb &limb : figure.limbs) add_limb(limb, thing, &sunk);
            if (sunk.points.empty()) continue;
            double needed = 0;
            const Way &way = way_out(sunk, &needed);
            Finding f;
            f.kind = "figure_through";
            f.node = figure.name;
            f.other = thing.name;
            for (const V3 &p : sunk.points) f.place.take(p);
            f.depth = sunk.depth;
            f.score = score::FIGURE + std::min(99.0, sunk.depth * 200);
            f.toward = v3(way.x, way.y, way.z);
            f.message = "'" + f.node + "' goes through '" + f.other + "' with " + joined(sunk.limbs) + ", " +
                        std::to_string((int)std::lround(sunk.depth * 100)) + " cm deep: move the figure " +
                        std::to_string((int)std::lround(needed * 100)) + " cm toward " + way.name;
            out->push_back(std::move(f));
        }
    }
}

}  // namespace daicheck
