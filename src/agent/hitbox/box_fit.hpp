// Fits the fewest simple shapes that follow a triangle soup within a tolerance.
#ifndef DAI_AGENT_BOX_FIT_HPP
#define DAI_AGENT_BOX_FIT_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daihitbox {

struct Triangle { dai_vec3 a, b, c; };

// The default tolerance: a player does not notice 6 cm.
const float DEFAULT_TOLERANCE = 0.06f;
const int MAX_BOXES = 48;

// Boxes (and cylinders/spheres for round things) in the space of the triangles,
// largest first. Holes wider than the tolerance stay open.
std::vector<dai_compound_part> fit(const std::vector<Triangle> &triangles, float tolerance);

}  // namespace daihitbox

#endif
