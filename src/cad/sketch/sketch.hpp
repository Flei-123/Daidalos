// A sketch of a recipe: its plane and the regions drawn on it, from ready made
// shapes, from a constrained drawing, or both.
#ifndef DAI_CAD_SKETCH_HPP
#define DAI_CAD_SKETCH_HPP

#include "../geometry.hpp"
#include "../recipe.hpp"
#include "profile.hpp"

namespace daicad {

struct Sketch {
    Frame               frame;
    std::vector<Region> regions;
    int                 freedom = 0;    /* of its constrained part */
    bool                constrained = false;
};

/* "plane": "XY" (default), "XZ", "YZ" or {origin, x, normal}; "offset" along the normal. */
bool read_frame(Recipe &recipe, const Value *sketch, const char *standard, const std::string &where, Frame &out);
bool read_sketch(Recipe &recipe, const Value *sketch, const char *standard_plane, const std::string &where, Sketch &out);

}  // namespace daicad

#endif
