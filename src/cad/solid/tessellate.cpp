#include "tessellate.hpp"

#include <algorithm>

namespace daicad {
namespace {

const int FEWEST = 32, MOST = 256;

}  // namespace

int circle_facets(double radius, double tolerance) {
    const double cosine = 1 - std::min(1.0, tolerance / std::max(radius, 1e-9));
    const double wanted = PI / std::max(1e-6, std::acos(cosine));
    int n = FEWEST;
    while (n < wanted && n < MOST) n *= 2;
    return n;
}

std::vector<double> arc_samples(double start, double sweep, double phase, int facets) {
    const double step = TAU / facets, low = std::min(start, start + sweep), high = std::max(start, start + sweep);
    /* A corner this close to an end would leave a sliver of a facet. */
    const double near = step * 0.05;
    std::vector<double> out{ 0 };
    for (double k = std::ceil((low + near - phase) / step); phase + k * step < high - near; ++k)
        out.push_back((phase + k * step - start) / sweep);
    std::sort(out.begin(), out.end());
    out.push_back(1);
    return out;
}

}  // namespace daicad
