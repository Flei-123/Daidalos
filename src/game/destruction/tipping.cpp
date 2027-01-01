// Overturning: everything above a layer falls as one when its weight no longer
// sits over what carries it. This is what topples a tower hit on one side.
#include "support.hpp"

#include <algorithm>

namespace daidestruct {
namespace {

struct Spot { float x, z; };

float turn(const Spot &o, const Spot &a, const Spot &b) {
    return (a.x - o.x) * (b.z - o.z) - (a.z - o.z) * (b.x - o.x);
}

// Monotone chain, counter clockwise.
std::vector<Spot> hull(std::vector<Spot> spots) {
    if (spots.size() < 3) return {};
    std::sort(spots.begin(), spots.end(),
              [](const Spot &a, const Spot &b) { return a.x != b.x ? a.x < b.x : a.z < b.z; });
    std::vector<Spot> out;
    for (int pass = 0; pass < 2; ++pass) {
        const size_t base = out.size();
        for (const Spot &p : spots) {
            while (out.size() >= base + 2 && turn(out[out.size() - 2], out.back(), p) <= 0) out.pop_back();
            out.push_back(p);
        }
        out.pop_back();
        std::reverse(spots.begin(), spots.end());
    }
    return out;
}

bool inside(const std::vector<Spot> &ring, const Spot &p) {
    for (size_t i = 0; i < ring.size(); ++i)
        if (turn(ring[i], ring[(i + 1) % ring.size()], p) < 0) return false;
    return ring.size() >= 3;
}

}  // namespace

std::vector<uint32_t> Frame::tipping() const {
    for (int level = 1; level < levels_; ++level) {
        std::vector<Spot> feet;
        std::vector<uint32_t> above;
        float x = 0, z = 0, mass = 0;
        for (uint32_t i = 0; i < size(); ++i) {
            if (!alive_[i] || level_[i] < level) continue;
            above.push_back(i);
            x += pieces_[i].center.x * weight_[i];
            z += pieces_[i].center.z * weight_[i];
            mass += weight_[i];
            const bool carried = std::any_of(near_[i].begin(), near_[i].end(), [&](uint32_t j) {
                return alive_[j] && level_[j] < level;
            });
            if (!carried) continue;
            const dai_vec3 &c = pieces_[i].center, &r = reach_[i];
            feet.insert(feet.end(), { { c.x - r.x, c.z - r.z }, { c.x + r.x, c.z - r.z },
                                      { c.x - r.x, c.z + r.z }, { c.x + r.x, c.z + r.z } });
        }
        if (mass > 0 && !inside(hull(feet), { x / mass, z / mass })) return above;
    }
    return {};
}

}  // namespace daidestruct
