// Questions to a baked grid: the node at a point, and the way between two.
#pragma once

#include "nav_grid.hpp"

#include <cstdint>
#include <map>
#include <vector>

namespace dainav {

// The unblocked node that fits the point best (not above it by more than a
// step), within `reach` metres; NO_NODE if there is none. `blocked` may be
// null: then every node counts.
int nearest_node(const Grid &grid, const std::vector<uint8_t> *blocked, dai_vec3 p,
                 float max_step, float reach);

// A way from one node to another beside the grid's own links.
struct Edge { int next = NO_NODE; int cost = 0; int link = 0; };
using Edges = std::multimap<int, Edge>;

struct Route {
    std::vector<int> nodes;             // from start to end, both included
    std::vector<int> via;               // per node: the link that led to it, 0 = walked
    bool complete = false;              // end == goal
};

// What A* remembers per node. Kept between searches: clearing it for a whole
// park would cost more than most searches, so each one only trusts the entries
// it has marked with its own number.
struct SearchMemory {
    struct Entry { uint32_t search = 0; int cost = 0, parent = NO_NODE, via = 0; };
    std::vector<Entry> entries;
    uint32_t search = 0;

    void begin(size_t nodes);
    int cost(int node) const { return entries[node].search == search ? entries[node].cost : INT32_MAX; }
};

// A*; where the goal cannot be reached, the way to the node nearest to it.
Route find_route(const Grid &grid, const std::vector<uint8_t> &blocked, int start, int goal,
                 SearchMemory *memory, const Edges *edges = nullptr);

// 0 for every node that can be walked to from `start`, 1 for all others: goes where
// nearest_node wants to know what is blocked.
void mark_out_of_reach(const Grid &grid, const std::vector<uint8_t> &blocked, int start,
                       std::vector<uint8_t> *out_of_reach);

// The corners of a route: nodes that cannot be skipped by walking straight.
std::vector<int> straighten(const Grid &grid, const std::vector<uint8_t> &blocked,
                            const std::vector<int> &nodes);

}  // namespace dainav
