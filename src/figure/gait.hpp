// Where a figure's feet (or a crawler's hands) are: planted on the ground until
// the body has left them behind, then swung to the next place. A planted limb
// never moves, so nothing slides, whatever the ground looks like.
#pragma once

#include "math.hpp"

#include <functional>
#include <vector>

namespace daifigure {

// Height of the ground below a point; false: there is none.
using Ground = std::function<bool(dai_vec3 from, float *height)>;

struct Step {
    dai_vec3 home{};            // where it rests, in the body's frame (-Z ahead)
    int group = 0;              // limbs of one group swing together
    dai_vec3 planted{};         // the point of contact, on the ground
    dai_vec3 from{}, to{};
    float swing = 1;            // 0..1, 1 = down
    bool set = false;
};

struct Gait {
    float stride = 0.5f;        // m between two places of one limb
    float lift = 0.12f;         // how high it swings
    float swing_time = 0.22f;   // s
    std::vector<Step> limbs;

    // One tick. `velocity`: of the body, m/s.
    void update(dai_vec3 position, float yaw, dai_vec3 velocity, float dt, const Ground &ground);
    // The floor under the body moved: everything on it goes along.
    void carry(dai_vec3 by);
    dai_vec3 foot(size_t limb) const;       // where it is now, swinging or not
};

}  // namespace daifigure
