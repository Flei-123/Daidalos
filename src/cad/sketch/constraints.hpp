// A sketch drawn roughly and then pinned down by dimensions and constraints:
// named points, lines, arcs and circles that a solver moves into place.
#ifndef DAI_CAD_CONSTRAINTS_HPP
#define DAI_CAD_CONSTRAINTS_HPP

#include "../recipe.hpp"
#include "profile.hpp"

namespace daicad {

/* Appends the solved edges of `sketch` (its "points", "lines", "arcs", "circles"
 * and "constraints") to `edges` and whole circles to `loops`. `freedom` is how many
 * ways the sketch can still move. */
bool solve_sketch(Recipe &recipe, const Value *sketch, const std::string &where,
                  std::vector<Segment> &edges, std::vector<Loop> &loops, int *freedom);

}  // namespace daicad

#endif
