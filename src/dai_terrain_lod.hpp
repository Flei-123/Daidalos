// Terrain arithmetic with no GPU in it: which nodes to draw at which level, and
// the automatic layer weights.
#ifndef DAI_TERRAIN_LOD_HPP
#define DAI_TERRAIN_LOD_HPP

#include "dai_render.h"

#include <cstdint>
#include <vector>

namespace daiterrain {

const uint32_t kNodeQuads = 16;   // every node is drawn with this grid
const uint32_t kMaxLevels = 8;
// A level's vertices have fully become the next coarser level at its range and
// start doing so this far between the previous range and its own.
const float kMorphStart = 0.6f;

// One instance of the grid: first sample, samples per quad, level.
struct Node { float x, z, step, level; };

struct Grid {
    const float *heights = nullptr;
    uint32_t samples = 0;
    float spacing = 1.0f;
    float origin[3] = { 0, 0, 0 };
};

struct Tree {
    uint32_t levels = 1;
    // Per level, per node (row major): lowest and highest height inside it.
    std::vector<float> min_y[kMaxLevels], max_y[kMaxLevels];
    uint32_t side[kMaxLevels] = {};
};

Tree build_tree(const Grid &g);

// Ranges never shorter than this keep neighbouring nodes within one level of
// each other and the coarser one unmorphed at the shared edge - without it the
// surface tears.
float min_range(float spacing);

struct Selection {
    const float *eye;                 // world position the levels are chosen for
    const float (*planes)[4];         // 6 frustum planes, nullptr = keep all
    float range0;                     // metres drawn at the finest level
};

void select(const Grid &g, const Tree &t, const Selection &s, std::vector<Node> *out);

// samples * samples * 4 bytes, see dai_terrain_desc::weights.
struct WeightRules {
    float shore_height;
    float rock_from, rock_full;     // degrees of slope, both 0 -> 35 and 51
};
std::vector<uint8_t> auto_weights(const Grid &g, const WeightRules &rules);

// Tileable value noise, `size` x `size` RGBA; each channel its own octave.
std::vector<uint8_t> detail_noise(uint32_t size);

} // namespace daiterrain

#endif
