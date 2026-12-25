// Coarser versions of a surface for the distance, whatever it is made of.
// Shared by recipes (assemble.cpp) and imported models (src/assetlib/model.cpp).
#ifndef DAI_MODELLING_LEVELS_HPP
#define DAI_MODELLING_LEVELS_HPP

#include "mesh.hpp"

namespace daimodel {

/* A level with a fraction of the triangles takes over at about that fraction
 * of the view height; a little later, so that the switch is not seen. */
const double kScreenPerRatio = 0.8;

/* Reduces to about `target` triangles. Never returns an empty mesh for one that
 * had triangles: a surface without any is drawn as a stand-in cube. */
TriMesh coarser(const TriMesh &full, size_t target);

} // namespace daimodel

#endif
