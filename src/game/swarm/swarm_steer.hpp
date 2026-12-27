// Many walkers toward one place without walking into each other. No engine state.
#ifndef DAI_GAME_SWARM_STEER_HPP
#define DAI_GAME_SWARM_STEER_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daigame {

struct Walker {
    dai_vec3 position{};
    dai_vec3 waypoint{};            // where it heads now
    float yaw = 0;                  // radians, 0 looks along +z
    float phase = 0;                // 0..1, shifts its animation
    float pace = 1;                 // its own share of the speed
    float walked = 0;               // seconds of animation
    bool arrived = false;
};

struct SwarmRules {
    float speed = 1.2f;             // m/s
    float spacing = 0.8f;           // metres between two
    float stop = 1.5f;              // metres before the goal
};

// `count` walkers spread over the box around `middle`, the same for the same seed.
std::vector<Walker> swarm_start(uint32_t count, dai_vec3 middle, dai_vec3 box, float spacing, uint32_t seed);
void swarm_step(std::vector<Walker> &walkers, dai_vec3 goal, const SwarmRules &rules, float dt);

}  // namespace daigame

#endif
