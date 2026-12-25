// Where the copies of a scatter node stand: by rule on the ground, or as a file
// of places says.
#ifndef DAI_LAND_SCATTER_RULES_HPP
#define DAI_LAND_SCATTER_RULES_HPP

#include "heightmap.hpp"

#include "dai_scatter.h"

namespace dailand {

// More would cost the memory and time of every frame without being seen.
const uint32_t MAX_PLACES = 1000000;

struct ScatterRules {
    float density = 100;                    // copies per hectare
    float size_x = 0, size_z = 0;           // metres around the middle
    float slope = 90;                       // degrees, not on steeper ground
    float low = 0, high = 0;                // world height; the same = anywhere
    float smallest = 1, largest = 1;
    float tint = 0;                         // 0..1, how far brightness strays from 1
    uint32_t seed = 1;
    const dai_water_desc *water = nullptr;  // nothing stands under it
};

// The same rules give the same places, and a place does not depend on the size
// of the area or on its neighbours. Without ground they lie at middle.y.
// `*density` becomes less where the area is too large for the one asked for.
std::vector<dai_scatter_place> scatter_by_rule(const ScatterRules &rules, const Ground &ground, dai_vec3 middle,
                                               float *density);

// Lines "x y z yaw scale width lean_x lean_z", relative to the node, angles in
// degrees; what is missing behind z changes nothing, # starts a comment.
bool read_places(const char *text, size_t size, dai_vec3 node, float tint, std::vector<dai_scatter_place> *out,
                 std::string *error);

}  // namespace dailand

#endif
