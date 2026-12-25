// What the running game remembers about its terrain, water and scatters.
#ifndef DAI_GAME_LAND_STATE_HPP
#define DAI_GAME_LAND_STATE_HPP

#include "land/far_card.hpp"
#include "land/heightmap.hpp"

#include "dai_doc.h"
#include "dai_scatter.h"

#include <cstdint>
#include <string>
#include <vector>

namespace daigame {

// Read once and kept over takes and restarts: a wide terrain is a big file.
struct GroundCache {
    std::string file;               // what `heights` were read from, also when that failed
    dailand::Heights heights;
    bool usable = false;
    std::string shown;              // what the renderer was last given
    bool drawn = false;
};

// A scatter as the renderer has it.
struct WornScatter {
    std::string key;                // what it was made of
    dai_node node = DAI_INVALID_NODE;
    dai_scatter handle = 0;
    dailand::FarCard card;
    dai_vec3 lowest{}, highest{};   // around its places, both 0 without any
};

// Starts over with every run.
struct LandRun {
    dai_node terrain = DAI_INVALID_NODE, water = DAI_INVALID_NODE;   // the first enabled ones
    std::vector<dai_node> scatters;
    uint64_t revision = 0;          // of the document the nodes were looked for in
    uint32_t ticks_since_search = 0;
    std::string solid;              // what the physics was last given
    dailand::Ground ground;         // map == nullptr: no terrain
    bool has_shore = false;
    float shore = 0;                // the water level the run began with
    double drift_x = 0, drift_z = 0;    // metres the waves have wandered
    double moment = 0;              // seconds after the last tick, see set_moment()
};

}  // namespace daigame

#endif
