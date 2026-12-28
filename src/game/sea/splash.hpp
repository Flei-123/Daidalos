// Waves that hit what stands in them (docs/SEA.md): where, how hard, what flies up and
// what gets wet. Looks only, the simulation does not see any of it.
#ifndef DAI_GAME_SPLASH_HPP
#define DAI_GAME_SPLASH_HPP

#include "dai_doc.h"
#include "dai_storm.h"

#include <vector>

namespace daigame {

// A piece of wall, or of the edge of a deck, that waves may hit.
struct SplashSite {
    dai_node node = DAI_INVALID_NODE;
    dai_vec3 local{};               // from the middle of the node's box, in its own axes
    dai_vec3 out{};                 // away from the wall, in those axes
    float half_height = 0;          // of the box
    float wide = 1;                 // metres of wall it stands for
    // what the water there did at the last tick
    bool begun = false;
    float level = 0, drift_x = 0, drift_z = 0;
    double rests_until = 0;         // seconds
};

struct Splash {
    dai_vec3 at{};                  // on the wall, where the water meets it
    dai_vec3 out{};                 // level, away from the wall
    float wide = 1;                 // metres
    float power = 0;                // metres per second the water came with
};

// Starts over with every run.
struct SplashRun {
    std::vector<SplashSite> sites;
    uint32_t ticks = 0;
    uint32_t bursts = 0;            // so far, for the seeds
    double silent_until = 0;        // seconds
    std::vector<dai_wet_spot> spots;
};

void update_splashes(double dt);    // once per tick

// splash_sites.cpp: the walls near the water and the eye.
std::vector<SplashSite> find_splash_sites(dai_vec3 eye, float level, float waves);

// splash_drops.cpp
void throw_drops(const Splash &splash, uint32_t seed);
// The wind tears drops off crests around the eye.
void throw_spindrift(dai_vec3 eye, float level, uint32_t tick);

// wet_spots.cpp
void wet_from(const Splash &splash);
void dry_spots(double dt);
void show_wet_spots();

}  // namespace daigame

#endif
