// The pictures smoke and flames wear, computed when they are first needed: no file
// to ship, and nothing in them is left to chance.
#ifndef DAI_PARTICLES_PICTURES_HPP
#define DAI_PARTICLES_PICTURES_HPP

#include <cstdint>
#include <vector>

namespace daiparticles {

struct Picture {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;
};

// Puffs of smoke, a grid of them. Per pixel: how much of a light from each of six
// sides reaches the eye through the puff's own inside. A puff is three-dimensional
// that way without being one: turned towards any lamp, it is dark on the far side.
const uint32_t PUFF_COLUMNS = 4, PUFF_ROWS = 2, PUFF_SIZE = 128;
struct PuffPictures {
    Picture near_sides;     // light from the right, from above, from the eye; alpha = how solid
    Picture far_sides;      // from the left, from below, from behind; alpha = where it frays first
};
PuffPictures puff_pictures();

// A small fire seen from the side, simulated: hot gas that rises, swirls and cools.
// Red = heat, green = soot. The pictures follow each other and end where they began.
const uint32_t FLAME_COLUMNS = 8, FLAME_ROWS = 4, FLAME_WIDTH = 96, FLAME_HEIGHT = 192;
const float FLAME_PICTURES_PER_SECOND = 24;
Picture flame_pictures();

}  // namespace daiparticles

#endif
