// The pictures smoke and flames wear, computed when they are first needed: no file
// to ship, and nothing in them is left to chance. kept_pictures.hpp does it once only.
#ifndef DAI_PARTICLES_PICTURES_HPP
#define DAI_PARTICLES_PICTURES_HPP

#include <cstdint>
#include <vector>

namespace daiparticles {

/* Raise it when what is computed here changes: kept pictures are made anew. */
const uint32_t PICTURES_VERSION = 1;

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

// A small fire seen from the side, simulated: gas that rises, swirls, tears and burns away.
// Red = light, green = gas that is left, blue and alpha = which way it moves (half = not at
// all, 0 and 1 = FLAME_FASTEST pixels per second). The last picture leads to the first.
const uint32_t FLAME_COLUMNS = 8, FLAME_ROWS = 6, FLAME_WIDTH = 160, FLAME_HEIGHT = 224;
const float FLAME_PICTURES_PER_SECOND = 24, FLAME_FASTEST = 700;
Picture flame_pictures();

}  // namespace daiparticles

#endif
