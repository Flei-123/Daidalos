// Where the bulbs and the wire of a string of lights are, in the node's own space.
// No renderer, no engine state: a test can ask it.
#ifndef DAI_GAME_LIGHT_STRING_SHAPE_HPP
#define DAI_GAME_LIGHT_STRING_SHAPE_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daigame {

struct StringSpec {
    const char *points = "";    // "x,y,z x,y,z | x,y,z x,y,z": runs of hooks
    float ring = 0;             // metres: also a closed circle in the local x-y plane
    float sag = 0;              // metres a span hangs through in its middle
    float spacing = 0.4f;       // metres between bulbs
};

struct StringShape {
    std::vector<std::vector<dai_vec3>> wires;   // polylines
    std::vector<dai_vec3> bulbs;                // evenly along the wires, in order
};

StringShape string_shape(const StringSpec &spec);
// 0..1, the same for the same bulb in every run: which one is broken.
float bulb_chance(uint32_t node, uint32_t bulb);

}  // namespace daigame

#endif
