// How finely round things are faceted while the kernel works on them.
#ifndef DAI_CAD_TESSELLATE_HPP
#define DAI_CAD_TESSELLATE_HPP

#include "../geometry.hpp"

#include <vector>

namespace daicad {

/* Facets of a full circle so that no chord is further than `tolerance` from it.
 * Always a power of two, so finer circles contain the corners of coarser ones. */
int circle_facets(double radius, double tolerance);

/* Parameters 0..1 along an arc from angle `start` over `sweep`: its ends and every
 * multiple of the facet angle in between, counted from `phase`. */
std::vector<double> arc_samples(double start, double sweep, double phase, int facets);

}  // namespace daicad

#endif
