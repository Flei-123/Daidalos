// Gradient materials: the colours run from the base of an element to its tip
// (v) and vary in brightness from element to element (u).
#ifndef DAI_MODELLING_RAMP_HPP
#define DAI_MODELLING_RAMP_HPP

#include "bake.hpp"

namespace daimodel {

V3 ramp_colour(const Material &m, double u, double v);

/* The same as a small texture. */
Maps ramp_maps(const Material &m);

/* The mesh with the UVs its gradient material reads. */
TriMesh with_ramp_uv(const TriMesh &mesh, const Material &m);

} // namespace daimodel

#endif
