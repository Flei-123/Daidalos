// Writing that something crosses or stands right in front of.
#include "rules.hpp"

#include <algorithm>
#include <cmath>

namespace daicheck {

using daimodel::add;
using daimodel::mul;
using daimodel::sub;

namespace {

const int COLUMNS = 48, ROWS = 24;
// Rays start just above the letters and look this far out.
const double LIFT = 0.003, REACH = 0.08;
// Below this share it is a screw head, not a covered word.
const double LEAST_SHARE = 0.02;

bool is_letter(const Solid &s) {
    const V3 size = s.bounds().size();
    return std::max({ size.x, size.y, size.z }) < 0.3 && s.mesh().triangle_count() > 0;
}

// What belongs to the sign itself: its letters and pins, and the sheet behind.
bool part_of_sign(const Thing &own, const Thing &other, const Solid &s, const Writing &w) {
    if (&own != &other) return false;
    const double front = daimodel::dot(sub(s.bounds().centre(), w.centre), w.normal);
    return front < 0.004 || is_letter(s);
}

struct Cover {
    int hits = 0;
    const Thing *by = nullptr;
    Bounds where;
};

Cover cover_of(const World &world, const Thing &own, const Writing &w) {
    Bounds face;
    for (int a : { -1, 1 })
        for (int b : { -1, 1 }) {
            const V3 corner = add(w.centre, add(mul(w.u, a), mul(w.v, b)));
            face.take(corner);
            face.take(add(corner, mul(w.normal, REACH)));
        }
    std::vector<std::pair<const Thing *, const Solid *>> near;
    for (const Thing &thing : world.things)
        for (const auto &s : thing.solids)
            if (s->bounds().meets(face, 0) && !part_of_sign(own, thing, *s, w)) near.push_back({ &thing, s.get() });
    Cover cover;
    for (int y = 0; y < ROWS && !near.empty(); ++y)
        for (int x = 0; x < COLUMNS; ++x) {
            const V3 at = add(w.centre, add(mul(w.u, (x + 0.5) * 2 / COLUMNS - 1), mul(w.v, (y + 0.5) * 2 / ROWS - 1)));
            const V3 from = add(at, mul(w.normal, LIFT));
            for (const auto &[thing, solid] : near) {
                if (!solid->bvh().occluded(from, w.normal, REACH)) continue;
                ++cover.hits;
                cover.by = thing;
                cover.where.take(at);
                break;
            }
        }
    return cover;
}

}  // namespace

void find_covered_text(const World &world, std::vector<Finding> *out) {
    for (const Thing &thing : world.things)
        for (const Writing &w : thing.writing) {
            const Cover cover = cover_of(world, thing, w);
            const double share = (double)cover.hits / (COLUMNS * ROWS);
            if (share < LEAST_SHARE) continue;
            Finding f;
            f.kind = "covered_text";
            f.node = thing.name;
            f.other = cover.by->name;
            f.place = cover.where;
            f.score = score::COVERED_TEXT + share * 100;
            f.toward = w.normal;
            f.message = "'" + cover.by->name + "' covers " + std::to_string((int)std::lround(share * 100)) +
                        " % of the writing on '" + thing.name + "': move the sign to a free area";
            out->push_back(std::move(f));
        }
}

}  // namespace daicheck
