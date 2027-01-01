// What the feet of a sampled clip say: which of them stand when, and how fast the figure
// has to travel for those to stay put. Works on any number of legs.
#pragma once

#include "math.hpp"

#include <cstdint>
#include <vector>

namespace daifigure {

// Where one leg can touch the ground in one frame: its ankle (or wrist) and its toe.
struct SolePoints { dai_vec3 at[2]; };

struct LegSamples {
    std::vector<SolePoints> frames;     // evenly over the clip, the last one not repeated
    float length = 1;                   // thigh plus shin, the unit of every threshold
    float rest_height = 0;              // ankle height in the bind pose
};

struct GaitMeasure {
    float speed[2] = { 0, 0 };          // x, z in model units per second, 0 = made to stand
    std::vector<uint8_t> contacts;      // per frame, bit n = leg n stands
};

// `known` is the travel the clip itself declares, null = find it.
GaitMeasure measure_gait(const std::vector<LegSamples> &legs, float frame_seconds, const float *known);

// Clip lengths from `share` (0..1) until leg `leg` stands again, going the way `pace` runs.
float share_until_planted(const std::vector<uint8_t> &contacts, size_t leg, float share, float pace);

// The point of a leg that carries it: the one closest to its own lowest in the clip.
struct SoleFloor { float y[2]; };
SoleFloor sole_floor(const LegSamples &leg);
int support_point(const SoleFloor &floor, const SolePoints &points);

}  // namespace daifigure
