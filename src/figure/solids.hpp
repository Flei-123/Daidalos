// How deep a ball sits in the primitive shapes a scene collides with. Exact distances,
// so a chain can be pushed out along a true normal instead of guessing from rays.
#pragma once

#include "math.hpp"

#include <vector>

namespace daifigure {

struct Solid {
    int shape = 0;              // dai_shape, never a compound
    dai_vec3 half{ 0, 0, 0 };
    dai_vec3 position{ 0, 0, 0 };
    dai_quat rotation{ 0, 0, 0, 1 };
    float bound() const { return length(half) + std::max(half.x, half.y); }  // a sphere around it
};

using Solids = std::vector<Solid>;

// Depth of the ball in the solid, <= 0: clear. `out` gets the way out (unit, world).
float depth_in(const Solid &solid, dai_vec3 centre, float radius, dai_vec3 *out);

}  // namespace daifigure
