// Which curve an edge is, told by points on it.
#ifndef DAI_CAD_CURVES_HPP
#define DAI_CAD_CURVES_HPP

#include "brep.hpp"

namespace daicad {

/* `points` run from the start to the end of the edge and lie on every surface in
 * `ids`. Lines, circles and ellipses come out exact, anything else as a spline. */
Curve fit_curve(const std::vector<Surface> &surfaces, const std::vector<int> &ids, const std::vector<V3> &points);

}  // namespace daicad

#endif
