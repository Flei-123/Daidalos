// The waves of the scene's water (docs/SEA.md), for picture and simulation.
#ifndef DAI_GAME_SEA_HPP
#define DAI_GAME_SEA_HPP

#include "lightning.hpp"

#include "sea/picture.hpp"

#include "dai_doc.h"

#include <memory>
#include <vector>

struct dai_water_desc;

namespace daigame {

// The waves themselves: worth keeping over takes and restarts, any moment of them can be
// calculated from the state of the wind alone.
struct SeaCache {
    std::unique_ptr<daisea::Field> field;
    std::unique_ptr<daisea::Picture> picture;
    double shown = -1;              // seconds the renderer has the waves of
    uint32_t shown_revision = 0;
};

struct WaterPoint {
    float y = 0;                    // of the world, metres
    float rise = 0;                 // metres per second
    float drift_x = 0, drift_z = 0; // metres the water there has been carried sideways by the waves
};
// The water at a place at the current tick. water_height() of staging.hpp is its y.
bool water_at(float x, float z, WaterPoint *out);

// How high the higher waves are now, trough to crest; 0 = a level lake.
float sea_height();
void apply_sea(const dai_water_desc *water, float alpha);
void release_sea();

// Plays what arrives until `now`.
void sound_thunder(std::vector<Strike> *strikes, double now);

}  // namespace daigame

#endif
