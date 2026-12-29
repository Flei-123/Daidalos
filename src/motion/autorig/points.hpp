// Evenly spread surface points, so that limb shapes do not depend on how a
// model happens to be triangulated.
#ifndef DAI_MOTION_AUTORIG_POINTS_HPP
#define DAI_MOTION_AUTORIG_POINTS_HPP

#include "../../modelling/mesh.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace daimotion {
namespace autorig {

using daimodel::TriMesh;
using daimodel::V3;
using daimodel::add;
using daimodel::length;
using daimodel::mul;
using daimodel::sub;
using daimodel::v3;

struct Box { V3 low, high; };

std::vector<V3> surface_points(const TriMesh &m, double spacing);
Box box_of(const std::vector<V3> &points);

/* Median of x and z, mean of y; `fallback` when nothing passes the test. */
template <class Test>
V3 centre_of(const std::vector<V3> &points, V3 fallback, Test wanted) {
    std::vector<double> x, z;
    double y = 0;
    for (const V3 &p : points)
        if (wanted(p)) { x.push_back(p.x); z.push_back(p.z); y += p.y; }
    if (x.empty()) return fallback;
    const size_t mid = x.size() / 2;
    std::nth_element(x.begin(), x.begin() + mid, x.end());
    std::nth_element(z.begin(), z.begin() + mid, z.end());
    V3 out = fallback;
    out.x = x[mid];
    out.y = y / x.size();
    out.z = z[mid];
    return out;
}

} // namespace autorig
} // namespace daimotion

#endif
