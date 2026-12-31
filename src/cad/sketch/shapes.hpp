// Ready made outlines of a sketch: rect, circle, ngon, slot, polygon and path.
#ifndef DAI_CAD_SHAPES_HPP
#define DAI_CAD_SHAPES_HPP

#include "../recipe.hpp"
#include "profile.hpp"

namespace daicad {

/* One entry of "shapes" as a closed loop. */
bool read_shape(Recipe &recipe, const Value *shape, const std::string &where, Loop &out);

/* "start" and "to" of a path: points, or {"to", "center" | "r" | "tangent"} for arcs.
 * `close` draws the last edge back to the start. */
bool read_path(Recipe &recipe, const Value *path, const std::string &where, bool close, Loop &out);

}  // namespace daicad

#endif
