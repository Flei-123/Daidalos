// The weather of the scene behind one number: node `storm` (docs/SEA.md). Everything that
// follows it asks here, so waves, wind, rain, clouds and spray never disagree.
#ifndef DAI_GAME_STORM_HPP
#define DAI_GAME_STORM_HPP

#include "lightning.hpp"

#include "dai_doc.h"
#include "dai_sky.h"

#include <vector>

namespace daigame {

struct SceneLight;

// A way from one strength to another that storm.blend() asked for.
struct StormRamp {
    bool on = false;
    float from = 0, to = 0;
    uint64_t begins = 0, ticks = 1;
};

// Starts over with every run.
struct StormRun {
    bool active = false;            // the scene has a storm node
    float strength = 0;
    dai_vec3 wind{};                // metres per second now, with its gusts
    double rain_x = 0, rain_z = 0;  // metres it has carried the rain
    float soaked = -1;              // 0..1, how wet the rain has made things; below 0: not begun
    StormRamp ramp;
    std::vector<Strike> strikes;    // those still to be heard, and the last one
    uint32_t strikes_asked = 0;     // by scripts and films
    dai_vec3 told{}, struck{};      // `storm.strike` a tick ago, and where it last struck
};

void update_storm(double dt);       // once per tick
// 0..1, 0 without a storm node.
float storm_strength();
dai_vec3 storm_wind();              // metres per second, 0 without a storm node
float storm_rain(const dai_node_desc &storm);   // that falls at the strength of now, 0..1
float storm_spray();                // share of the usual spray; 1 without a storm node
// Goes to another strength within `seconds`, softly. false: no storm node.
bool blend_storm(float to, double seconds);
// A strike above this place now. false: no storm node.
bool strike_lightning(float x, float z);

// ---- what follows it -----------------------------------------------------
// Rain, wetness and fog of the environment, and the light of a strike in place of the sun.
void light_storm(double late, SceneLight *light);
void cloud_storm(dai_painted_sky *sky);
// How the clouds of a sky node move now, the storm's push included.
dai_vec3 cloud_speed(const dai_node_desc &sky);
float cloud_change(const dai_node_desc &sky);
void release_storm_look();
float storm_haze();                 // per metre, for the air of a painted sky
// The wind an emitter stands in: next to nothing below a roof.
dai_vec3 wind_at(dai_vec3 place);

}  // namespace daigame

#endif
