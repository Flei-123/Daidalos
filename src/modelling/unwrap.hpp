// Automatic UV atlas (xatlas, MIT).
#ifndef DAI_MODELLING_UNWRAP_HPP
#define DAI_MODELLING_UNWRAP_HPP

#include "mesh.hpp"

#include <string>

namespace daimodel {

/* Gives the mesh UVs in 0..1 without overlaps, sized for a texture of
 * `resolution` texels. Vertices on chart seams are duplicated; `source` (one
 * entry per triangle) keeps its order because triangles are not reordered. */
bool unwrap(TriMesh &m, int resolution, std::string *err);

} // namespace daimodel

#endif
