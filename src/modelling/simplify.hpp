// Triangle budgets (meshoptimizer, MIT). Used for part budgets and LODs.
#ifndef DAI_MODELLING_SIMPLIFY_HPP
#define DAI_MODELLING_SIMPLIFY_HPP

#include "mesh.hpp"

namespace daimodel {

/* Reduces to about `target` triangles. Keeps a subset of the input vertices,
 * so skin weights and UVs stay exact; UV seams and open borders are honoured
 * through the attribute metric. `drop_small` also removes whole tiny pieces
 * (needles, spikes), which only a distant level of detail may do. */
TriMesh simplify(const TriMesh &m, size_t target_triangles, bool drop_small = false);

} // namespace daimodel

#endif
