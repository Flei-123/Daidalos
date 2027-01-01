// A ground fire of the running game: the grid, and the flames and smoke that
// show it (docs/DESTRUCTION.md).
#ifndef DAI_GAME_WILDFIRE_HPP
#define DAI_GAME_WILDFIRE_HPP

#include "spread.hpp"

#include "dai_particles.h"

#include <string>
#include <vector>

namespace daigame {

struct FireBlock {
    dai_emitter flame = 0, smoke = 0;
    bool made = false, on = false, scorched = false;
};

struct Wildfire {
    daifire::Grid grid;
    float west = 0, north = 0;          // world x and z of the grid's corner
    std::string scorch;                 // material of the mark it leaves, may be empty
    std::vector<FireBlock> blocks;
};

struct WildfireRun {
    std::vector<Wildfire> fires;
    uint32_t ticks = 0;
};

// A field of `size` metres around (x, z) that can burn. Returns its number.
int make_wildfire(float x, float z, float size, const daifire::Rules &rules, const std::string &scorch);
bool ignite_at(float x, float z);
void update_wildfires();

}  // namespace daigame

#endif
