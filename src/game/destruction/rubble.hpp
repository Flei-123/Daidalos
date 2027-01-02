// Loose bits thrown about by a break or a dig. Pictures only: they fly, come to lie
// on the ground and nothing bumps into them, so a thousand cost the physics nothing.
#ifndef DAI_GAME_DESTRUCTION_RUBBLE_HPP
#define DAI_GAME_DESTRUCTION_RUBBLE_HPP

#include "dai_render.h"
#include "dai_scene.h"

#include <cstdint>
#include <vector>

namespace daigame {

const int SLAB_LOOKS = 6;       // differently cracked slabs per thin axis
const int CLOD_LOOKS = 5;

struct RubbleBit {
    dai_entity entity = DAI_INVALID_ENTITY;
    dai_vec3 position{}, velocity{}, axis{ 0, 1, 0 };
    float angle = 0, turn = 0;      // radians, radians per second
    float size = 0.2f;
    float floor = 0;                // height it comes to lie at
    bool resting = false;
};

// Bits and the broken-concrete meshes, all of one run.
struct RubbleRun {
    std::vector<RubbleBit> bits;
    dai_mesh slabs[3][SLAB_LOOKS] = {};
    dai_mesh clods[CLOD_LOOKS] = {};
    uint32_t dice = 1;
};

struct Throw {
    dai_vec3 at{};
    dai_vec3 spread{ 1, 1, 1 };     // half the room they start in, metres
    dai_vec3 color{ 0.4f, 0.38f, 0.35f };
    int count = 0;
    float size = 0.25f;             // half extent of the largest
    float out = 3, up = 3;          // m/s away from `at` and upwards
};

void throw_rubble(const Throw &t);
void update_rubble(float dt);
// The cracked mesh for a slab thinnest along `thin`; 0 without a renderer.
dai_mesh cracked_mesh(int thin, uint32_t number);
void release_rubble_meshes();

}  // namespace daigame

#endif
