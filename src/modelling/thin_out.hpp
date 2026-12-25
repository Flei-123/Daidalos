// Coarser versions of foliage: a cloud of needles or leaves cannot be
// simplified by collapsing edges, only by drawing fewer of them.
#ifndef DAI_MODELLING_THIN_OUT_HPP
#define DAI_MODELLING_THIN_OUT_HPP

#include "mesh.hpp"

namespace daimodel {

/* Most triangles belong to separate pieces that are tiny next to the mesh. */
bool is_cloud(const TriMesh &m);

/* The needles and what carries them. Appends to both. */
void split_cloud(const TriMesh &m, TriMesh *tiny, TriMesh *rest);

/* Reduces to about `target` triangles by keeping every n-th tiny piece, spread
 * evenly, and enlarging it so that the covered area stays the same. Larger
 * pieces are left alone. */
TriMesh thin_out(const TriMesh &m, size_t target_triangles);

} // namespace daimodel

#endif
