// Questions to a baked grid: the node at a point, and the way between two.
#pragma once

#include "nav_grid.hpp"

#include <cstdint>
#include <vector>

namespace dainav {

// The unblocked node that fits the point best (not above it by more than a
// step), within `reach` metres; NO_NODE if there is none.
int nearest_node(const Grid &grid, const std::vector<uint8_t> &blocked, dai_vec3 p,
                 float max_step, float reach);

struct Route {
    std::vector<int> nodes;             // from start to end, both included
    bool complete = false;              // end == goal
};

// A*; where the goal cannot be reached, the way to the node nearest to it.
Route find_route(const Grid &grid, const std::vector<uint8_t> &blocked, int start, int goal);

// The corners of a route: nodes that cannot be skipped by walking straight.
std::vector<int> straighten(const Grid &grid, const std::vector<uint8_t> &blocked,
                            const std::vector<int> &nodes);

}  // namespace dainav
