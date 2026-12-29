// What a dai_nav keeps, shared by the files of its C API.
#pragma once

#include "nav_grid.hpp"
#include "nav_search.hpp"

#include "dai_world.hpp"

#include <map>

namespace dainav {

// The ground of one floor that moves, in its own frame.
struct FloorGrid {
    uint64_t key = 0;
    Grid grid;
    SearchMemory memory;
};

// A body's shapes placed at `origin`, turned by `rotation`.
void append_body(const dai::BodySlot &body, dai_vec3 origin, dai_quat rotation, std::vector<Solid> *out);
// Where the body's shapes are placed now (a compound reports its centre of mass).
dai_vec3 shape_origin(const dai::BodySlot &body);

}  // namespace dainav

struct dai_nav {
    dai_world *world = nullptr;
    dai_nav_settings settings{};
    std::map<dai_body, dai_nav_role> roles;
    dainav::Grid grid;
    std::vector<uint8_t> blocked;           // per node
    dainav::SearchMemory memory;
    std::vector<uint8_t> out_of_reach;      // of the last start dai_nav_reach was asked for
    uint64_t ground_key = 0, obstacle_key = 0;
    uint32_t builds = 0;
    float build_ms = 0;
    std::vector<dai_nav_link> links;
    std::map<dai_body, dainav::FloorGrid> floors;
};

