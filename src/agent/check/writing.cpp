#include "writing.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace daicheck {
namespace {

const double LETTER_DEPTH = 0.0031, LETTER_SIZE = 0.3, BACKING = 0.008;
const size_t LEAST_LETTERS = 5;
const double NEIGHBOUR = 0.12;             // letters and lines of one sign are closer than this

double along(const V3 &p, int axis) { return axis == 0 ? p.x : axis == 1 ? p.y : p.z; }

V3 unit(int axis, double sign) {
    return daiblock::v3(axis == 0 ? sign : 0, axis == 1 ? sign : 0, axis == 2 ? sign : 0);
}

// The axis a letter is thin along, -1 when it is no letter.
int flat_axis(const Solid &s) {
    const V3 size = s.bounds().size();
    for (int axis = 0; axis < 3; ++axis)
        if (along(size, axis) < LETTER_DEPTH && along(size, (axis + 1) % 3) < LETTER_SIZE &&
            along(size, (axis + 2) % 3) < LETTER_SIZE)
            return axis;
    return -1;
}

// +1 or -1: the side the letters are read from, away from what holds them. 0: they float.
int reading_side(const std::vector<std::unique_ptr<Solid>> &solids, const Bounds &letters, int axis) {
    const V3 mid = letters.centre();
    for (int sign : { 1, -1 }) {
        const V3 back = unit(axis, -sign);
        for (const auto &s : solids)
            if (flat_axis(*s) != axis && s->bvh().occluded(mid, back, BACKING)) return sign;
    }
    return 0;
}

// Signs that share a plane (the doors along a corridor) are told apart by distance.
std::vector<std::vector<const Solid *>> clusters(std::vector<const Solid *> rest) {
    std::vector<std::vector<const Solid *>> out;
    while (!rest.empty()) {
        std::vector<const Solid *> group{ rest.back() };
        rest.pop_back();
        for (size_t i = 0; i < group.size(); ++i)
            for (size_t j = 0; j < rest.size();) {
                if (!group[i]->bounds().meets(rest[j]->bounds(), NEIGHBOUR)) { ++j; continue; }
                group.push_back(rest[j]);
                rest[j] = rest.back();
                rest.pop_back();
            }
        out.push_back(std::move(group));
    }
    return out;
}

}  // namespace

std::vector<Writing> find_writing(const std::vector<std::unique_ptr<Solid>> &solids) {
    std::map<std::pair<int, long>, std::vector<const Solid *>> planes;
    for (const auto &s : solids) {
        const int axis = flat_axis(*s);
        if (axis >= 0) planes[{ axis, std::lround(along(s->bounds().lo, axis) * 1000) }].push_back(s.get());
    }
    std::vector<Writing> out;
    for (const auto &[plane, in_plane] : planes)
    for (const std::vector<const Solid *> &letters : clusters(in_plane)) {
        if (letters.size() < LEAST_LETTERS) continue;
        const int axis = plane.first;
        Bounds box;
        for (const Solid *s : letters) box.take(s->bounds());
        const int sign = reading_side(solids, box, axis);
        if (!sign) continue;
        const V3 half = daimodel::mul(box.size(), 0.5);
        Writing w;
        w.normal = unit(axis, sign);
        w.centre = daimodel::add(box.centre(), daimodel::mul(w.normal, along(half, axis)));
        w.u = unit((axis + 1) % 3, along(half, (axis + 1) % 3));
        w.v = unit((axis + 2) % 3, along(half, (axis + 2) % 3));
        out.push_back(w);
    }
    return out;
}

}  // namespace daicheck
