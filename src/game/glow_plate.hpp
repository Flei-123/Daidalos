// The shape of a flat plate that faces +z, read from its triangles: what the
// glow of edge-lit glass is computed from (game_glow.cpp).
#ifndef DAI_GAME_GLOW_PLATE_HPP
#define DAI_GAME_GLOW_PLATE_HPP

#include "daidalos.h"

#include <cstdint>
#include <vector>

namespace daigame {

struct GlowPlate {
    std::vector<dai_vec2> outline;  // of the front, around `middle`
    dai_vec3 middle{};              // of the plate
    float extent = 0;               // side of the square around `middle` that holds the outline
    float area = 0;                 // of the front
    float depth = 0;
};

// false: nothing of it faces +z.
bool read_glow_plate(const std::vector<dai_vec3> &points, const std::vector<uint32_t> &indices, GlowPlate *out);

}  // namespace daigame

#endif
