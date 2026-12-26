// Round tubes through points another shape has found: piping along a seam, the
// branches of a growth.
#ifndef DAI_MODELLING_SWEEP_HPP
#define DAI_MODELLING_SWEEP_HPP

#include "mesh.hpp"

namespace daimodel {

TriMesh tube(const std::vector<V3> &points, bool closed, double radius, int segments);

/* Closed, with a radius per point and a pointed end; a ring about every `spacing` metres. */
TriMesh tapered_tube(const std::vector<V3> &points, const std::vector<double> &radii, double spacing, int segments);

} // namespace daimodel

#endif
