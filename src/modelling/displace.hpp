// Noise displacement, written as a list of layers in the recipe. Field shapes
// apply it to the distance field, where it cannot fold the surface over
// itself; polygon shapes move their vertices.
#ifndef DAI_MODELLING_DISPLACE_HPP
#define DAI_MODELLING_DISPLACE_HPP

#include "json_read.hpp"

namespace daimodel {

/* Outward offset in metres at p. */
double displacement(const Json &layers, V3 p);

/* The largest offset the layers can produce. */
double displacement_reach(const Json &layers);

void displace_vertices(TriMesh &m, const Json &layers);

} // namespace daimodel

#endif
