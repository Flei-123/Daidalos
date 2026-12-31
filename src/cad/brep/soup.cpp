#include "soup.hpp"

#include <algorithm>
#include <map>
#include <tuple>

namespace daicad {
namespace {

const double WELD = 1e-5;   /* mm; above the boolean's own snapping */

class Welder {
public:
    explicit Welder(std::vector<V3> &points) : points_(points) {}

    int index(V3 p) {
        const long long x = cell(p.x), y = cell(p.y), z = cell(p.z);
        for (long long dx = -1; dx <= 1; ++dx)
            for (long long dy = -1; dy <= 1; ++dy)
                for (long long dz = -1; dz <= 1; ++dz) {
                    const auto found = cells_.find({ x + dx, y + dy, z + dz });
                    if (found == cells_.end()) continue;
                    for (int i : found->second)
                        if (length(sub(points_[(size_t)i], p)) < WELD) return i;
                }
        points_.push_back(p);
        cells_[{ x, y, z }].push_back((int)points_.size() - 1);
        return (int)points_.size() - 1;
    }

private:
    static long long cell(double v) { return (long long)std::floor(v / WELD); }
    std::vector<V3> &points_;
    std::map<std::tuple<long long, long long, long long>, std::vector<int>> cells_;
};

/* A corner that lies a hair beside an edge can be sewn into it as a spike: out to
 * the corner and straight back. Both ways cancel, so the spike goes. */
void drop_spikes(std::vector<int> &v) {
    for (size_t k = 0; k < v.size() && v.size() >= 3;) {
        const size_t n = v.size();
        if (v[(k + n - 1) % n] != v[(k + 1) % n]) { ++k; continue; }
        /* The tip and one of the two equal corners beside it. */
        const size_t twin = (k + 1) % n;
        v.erase(v.begin() + (long)std::max(k, twin));
        v.erase(v.begin() + (long)std::min(k, twin));
        k = 0;
    }
}

}  // namespace

bool Soup::build(const Body &body, std::string *error) {
    std::vector<daiblock::Poly> polys = body.polys;
    daiblock::detail::seal(polys);      /* splits edges that have a corner resting on them */
    Welder welder(points);
    for (const daiblock::Poly &p : polys) {
        std::vector<int> v;
        for (const V3 &q : p.pts) {
            const int i = welder.index(q);
            if (v.empty() || v.back() != i) v.push_back(i);
        }
        while (v.size() > 1 && v.front() == v.back()) v.pop_back();
        drop_spikes(v);
        if (v.size() >= 3) polygons.push_back({ v, p.tag, p.normal });
    }
    for (size_t i = 0; i < polygons.size(); ++i) {
        const std::vector<int> &v = polygons[i].v;
        for (size_t k = 0; k < v.size(); ++k)
            if (!owner.emplace(key(v[k], v[(k + 1) % v.size()]), (int)i).second) {
                *error = "the solid is not clean where parts touch in an edge or a point: overlap them or keep them apart";
                return false;
            }
    }
    for (const auto &edge : owner)
        if (!owner.count((edge.first << 32) | (edge.first >> 32))) {
            const V3 at = points[(size_t)(edge.first >> 32)];
            *error = "the boolean left a gap near [" + std::to_string(at.x) + ", " + std::to_string(at.y) + ", " +
                     std::to_string(at.z) + "]: faces that only just touch there; move one a little";
            return false;
        }
    if (polygons.empty()) { *error = "nothing is left of the part"; return false; }
    return true;
}

}  // namespace daicad
