#include "levels.hpp"

#include "simplify.hpp"
#include "thin_out.hpp"

#include <algorithm>

namespace daimodel {

namespace {

/* What stems and twigs may take of a cloud's budget: needles make the crown. */
const double kStemShare = 0.35;

/* A budget counts as met up to this much over it. */
bool met(const TriMesh &m, size_t target) { return !m.empty() && m.triangle_count() * 2 <= target * 3; }

/* When the budget is missed whole tiny pieces are dropped, with a tight error
 * so that the model itself stays. */
TriMesh coarser_body(const TriMesh &full, size_t target) {
    const TriMesh collapsed = simplify(full, target);
    if (met(collapsed, target)) return collapsed;
    const TriMesh dropped = simplify(collapsed.empty() ? full : collapsed, target, true);
    return !dropped.empty() ? dropped : !collapsed.empty() ? collapsed : full;
}

/* Collapsing edges cannot shrink a cloud of needles, that one is thinned out. */
TriMesh coarser_cloud(const TriMesh &full, size_t target) {
    TriMesh needles, stems;
    split_cloud(full, &needles, &stems);
    const size_t for_stems = std::max<size_t>(1, (size_t)(kStemShare * (double)target));
    if (stems.triangle_count() > for_stems) stems = coarser_body(stems, for_stems);
    append(stems, needles);
    const TriMesh thinned = thin_out(stems, target);
    /* a handful of larger things looks like a cloud too, but may not vanish */
    return thinned.empty() ? coarser_body(full, target) : thinned;
}

} // namespace

TriMesh coarser(const TriMesh &full, size_t target) {
    if (full.triangle_count() <= target) return full;
    return is_cloud(full) ? coarser_cloud(full, target) : coarser_body(full, target);
}

} // namespace daimodel
