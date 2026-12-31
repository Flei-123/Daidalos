// A smooth (C2) cubic B-spline through points, with given directions at its ends.
#ifndef DAI_CAD_SPLINE_HPP
#define DAI_CAD_SPLINE_HPP

#include "brep.hpp"

namespace daicad {

/* At least three distinct points; `first` and `last` are unit tangents. Fills the
 * control points and knots of `out`, parametrised by chord length. */
void spline_through(const std::vector<V3> &points, V3 first, V3 last, Curve &out);

}  // namespace daicad

#endif
