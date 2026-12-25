// Meshes of the lake view, built in code: spruces and the glass blocks of the mark.
#ifndef DAI_LAKE_GEOMETRY_HPP
#define DAI_LAKE_GEOMETRY_HPP

#include "dai_render.h"

#include <vector>

namespace lake {

struct Geometry {
    std::vector<dai_vertex> verts;
    std::vector<uint32_t> idx;
};

// One unit tall with its foot at the origin. `detail` 0 is the finest of SPRUCE_LEVELS.
// u is the snow on a twig, 0 on its underside.
const int SPRUCE_LEVELS = 3;
Geometry spruce(int variant, int detail);

// An outline (any shape without holes, against the clock) pulled out along z with
// round edges. u and v are its x and y over `extent`, 0.5 in the middle.
Geometry rounded_block(const std::vector<dai_vec2> &outline, float depth, float bevel, float extent);

} // namespace lake

#endif
