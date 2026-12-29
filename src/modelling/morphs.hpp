// Morphs on meshes that did not bring them along: coarser levels, things that sit on
// a face.
#ifndef DAI_MODELLING_MORPHS_HPP
#define DAI_MODELLING_MORPHS_HPP

#include "mesh.hpp"

namespace daimodel {

/* `coarse` was thinned out of `full` and keeps its places, not its vertices. */
void carry_morphs(const TriMesh &full, TriMesh &coarse);

/* What lies within `reach` of the leader moves as the leader does there. */
void take_morphs(const TriMesh &leader, double reach, TriMesh &m);

} // namespace daimodel

#endif
