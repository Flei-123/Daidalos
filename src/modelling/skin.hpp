// Automatic skin weights from the skeleton that shaped the body.
#ifndef DAI_MODELLING_SKIN_HPP
#define DAI_MODELLING_SKIN_HPP

#include "skeleton.hpp"

namespace daimodel {

/* Binds every vertex to the nearest bones (four at most), then smooths the
 * weights across the surface. `allowed` limits the joints that may pull; an
 * empty list allows all. */
void bind_skin(TriMesh &m, const Skeleton &skeleton, const std::vector<int> &allowed);

/* Every vertex follows one joint. */
void bind_rigid(TriMesh &m, int joint);

/* What touches the leader moves exactly as the leader's skin does there, so no
 * gap opens when a joint bends; further off than `reach` nothing changes. */
void follow_skin(TriMesh &m, const TriMesh &leader, double reach);

} // namespace daimodel

#endif
