// A round tube through points: piping along a seam that another shape found.
#ifndef DAI_MODELLING_SWEEP_HPP
#define DAI_MODELLING_SWEEP_HPP

#include "mesh.hpp"

namespace daimodel {

TriMesh tube(const std::vector<V3> &points, bool closed, double radius, int segments);

} // namespace daimodel

#endif
