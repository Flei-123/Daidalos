// Floating: a hull follows the water below its four corners like a damped spring.
// The water is a function, so the game asks its water and a test its own waves.
#pragma once

#include "daidalos.h"

#include <functional>

namespace daifloat {

// False where there is no water.
using Water = std::function<bool(float x, float z, float *y)>;

struct Hull {
    dai_vec3 half_extent{};
    float buoyancy = 6;         // spring towards the water, 1/s^2
    float damping = 1.5f;       // 1/s
    float draft = 0.5f;         // part of the height below the surface at rest
};

// Where a floating thing is and how it moves; heading is what it was built with.
struct Floating {
    dai_vec3 position{};
    dai_quat heading{ 0, 0, 0, 1 };
    float rise = 0;             // m/s
    float pitch = 0, pitch_rate = 0;    // about its x, radians
    float roll = 0, roll_rate = 0;      // about its z
};

// The rest the water asks for right now. False when a corner has no water.
struct Level {
    float height = 0, pitch = 0, roll = 0;
};
bool water_level(const Water &water, const Hull &hull, dai_vec3 position, dai_quat heading, Level *out);

// One tick of a pose driven hull; `rotation` receives the whole orientation.
void advance(Floating &it, const Hull &hull, const Water &water, float dt, dai_quat *rotation);

}  // namespace daifloat
