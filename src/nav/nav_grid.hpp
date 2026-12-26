// The baked ground: per grid column the places one can stand, linked to their
// neighbours. Knows nothing about worlds or obstacles that move.
#pragma once

#include "nav_solid.hpp"

#include "dai_nav.h"

#include <cstdint>
#include <vector>

namespace dainav {

const int DIRECTIONS = 8;
// Straight ones first; diagonal i + 4 needs both straight ones beside it.
const int STEP_X[DIRECTIONS] = { 1, -1, 0, 0, 1, 1, -1, -1 };
const int STEP_Z[DIRECTIONS] = { 0, 0, 1, -1, 1, -1, 1, -1 };
const int NO_NODE = -1;

// Heights in millimetres: equal ground gives equal numbers on every platform.
inline int32_t millimetres(float metres) { return (int32_t)(metres * 1000.0f + (metres < 0 ? -0.5f : 0.5f)); }

struct Node {
    int32_t column = 0;
    int32_t height = 0;                 // of the floor, mm
    int32_t ceiling = INT32_MAX;        // mm
    bool sloped = false;
    int32_t link[DIRECTIONS];
};

struct Terrain {
    const float *heights = nullptr;     // samples * samples, above origin.y
    int samples = 0;
    float spacing = 0;
    dai_vec3 origin{};
};

struct Grid {
    Frame frame;
    std::vector<uint32_t> first;        // nodes of column i: [first[i], first[i + 1])
    std::vector<Node> nodes;

    dai_vec3 point(int node) const;
};

// Picks the area and resolution from the settings and what there is to cover.
Frame frame_for(const dai_nav_settings &settings, const std::vector<Solid> &solids,
                const Terrain &terrain, float *floor_y, float *top_y);

Grid build_grid(const dai_nav_settings &settings, const std::vector<Solid> &solids, const Terrain &terrain);

}  // namespace dainav
