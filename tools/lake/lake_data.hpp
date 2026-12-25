// What prepare.py has written: the valley, its trees and the outlines of the glass mark.
#ifndef DAI_LAKE_DATA_HPP
#define DAI_LAKE_DATA_HPP

#include "daidalos.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace lake {

struct Land {
    uint32_t samples = 0;
    float spacing = 0, min_x = 0, max_z = 0;    // row 0 is the farthest, at max_z - (samples - 1) * spacing
    std::vector<float> heights;
};

struct Tree { float x, ground, z, height; };

const int PIECES = 4;       // light blue, dark blue, upper and lower teal

// In heights of the mark, its middle at 0, y up.
struct Sculpture {
    float extent = 0;       // side of the square around all of it
    std::array<std::vector<dai_vec2>, PIECES> block, core;
};

struct Data {
    Land land;
    std::vector<Tree> trees;
    Sculpture sculpture;
};

bool load(const std::string &folder, Data *out, std::string *error);

} // namespace lake

#endif
