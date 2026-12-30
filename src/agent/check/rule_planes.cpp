// Two nodes with faces in one plane, looking the same way: they flicker.
// Faces that look at each other (a box on a floor) are never paired.
#include "rules.hpp"

#include "../../modelling/coplanar.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

namespace daicheck {

using daimodel::add;
using daimodel::mul;

namespace {

const double LEAST_AREA = 0.002;           // m2 per pair of nodes
const double OUTSIDE = 0.002;

// Something right in front hides the flicker.
bool hidden(const World &world, const V3 &at) {
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids)
            if (s->inside(at)) return true;
    return false;
}

struct Patch {
    double area = 0;
    Bounds place;
    V3 normal;
};

std::string number(double v) {
    char text[32];
    std::snprintf(text, sizeof(text), "%.3f", v);
    return text;
}

}  // namespace

void find_shared_planes(const World &world, std::vector<Finding> *out) {
    std::vector<const daimodel::TriMesh *> meshes;
    std::vector<size_t> owner;
    for (size_t t = 0; t < world.things.size(); ++t)
        for (const auto &s : world.things[t].solids) {
            meshes.push_back(&s->mesh());
            owner.push_back(t);
        }
    std::map<std::pair<size_t, size_t>, Patch> patches;
    for (const daimodel::Shared &s : daimodel::shared_faces(meshes, owner)) {
        if (hidden(world, add(s.at, mul(s.normal, OUTSIDE)))) continue;
        Patch &p = patches[{ owner[s.a], owner[s.b] }];
        p.area += s.area;
        p.place.take(s.at);
        p.normal = s.normal;
    }
    for (const auto &[pair, p] : patches) {
        if (p.area < LEAST_AREA) continue;
        Finding f;
        f.kind = "shared_plane";
        f.node = world.things[pair.first].name;
        f.other = world.things[pair.second].name;
        f.place = p.place;
        f.score = score::SHARED_PLANE + std::min(99.0, p.area * 100);
        f.toward = p.normal;
        f.message = "'" + f.node + "' and '" + f.other + "' share a plane, " + number(p.area) + " m2 facing (" +
                    number(p.normal.x) + ", " + number(p.normal.y) + ", " + number(p.normal.z) +
                    "): move one by 2 mm or cut it";
        out->push_back(std::move(f));
    }
}

}  // namespace daicheck
