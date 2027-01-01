// What the running game remembers about its terrain, water and scatters.
#ifndef DAI_GAME_LAND_STATE_HPP
#define DAI_GAME_LAND_STATE_HPP

#include "land/far_card.hpp"
#include "land/heightmap.hpp"
#include "sea/splash.hpp"
#include "sea/storm.hpp"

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
    std::vector<float> pristine;    // as read, while a run has dug into it
    uint32_t version = 0;           // of the heights
    bool repaint = false;           // the renderer still has the old ones
};

// A scatter as the renderer has it.
struct WornScatter {
    std::string key;                // what it was made of
    dai_node node = DAI_INVALID_NODE;
    dai_scatter handle = 0;
    dailand::FarCard card;
    dai_vec3 lowest{}, highest{};   // around its places, both 0 without any
};

// How far something that flows has come. The renderer wants one speed since
// second 0. A speed that changes on the way (a film track, a script) must not
// move what has already drifted, so it gets the mean of what there was.
struct Drift {
    double x = 0, z = 0;
    void go(const dai_vec3 &speed, double seconds) { x += speed.x * seconds; z += speed.z * seconds; }
    // `late`: seconds since the last go(), `seconds`: since the start, with them.
    dai_vec2 mean(const dai_vec3 &speed, double late, double seconds) const {
        if (seconds <= 0) return dai_vec2{ speed.x, speed.z };
        return dai_vec2{ (float)((x + speed.x * late) / seconds), (float)((z + speed.z * late) / seconds) };
    }
};

// Starts over with every run.
struct LandRun {
    // the first enabled ones
    dai_node terrain = DAI_INVALID_NODE, water = DAI_INVALID_NODE, sky = DAI_INVALID_NODE, air = DAI_INVALID_NODE;
    dai_node storm = DAI_INVALID_NODE;
    std::vector<dai_node> scatters;
    uint64_t revision = 0;          // of the document the nodes were looked for in
    uint32_t ticks_since_search = 0;
    std::string solid;              // what the physics was last given
    dailand::Ground ground;         // map == nullptr: no terrain
    bool has_shore = false;
    float shore = 0;                // the water level the run began with
    Drift waves, clouds, cloud_shapes, mist;
    StormRun weather;
    SplashRun splashes;
    bool dug = false;               // this run changed the heights
    std::string sky_error;          // already in the log
};

}  // namespace daigame

#endif
