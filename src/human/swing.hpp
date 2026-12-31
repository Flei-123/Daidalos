// Bones for what hangs loose: hair below the ears and the hem of a skirt or robe get
// joint chains ("hair_*", "cloth_*"), which the engine swings (src/figure/spring.hpp).
#pragma once

#include "figure.hpp"

namespace daihuman {

void add_swing_chains(Figure &figure);

}  // namespace daihuman
