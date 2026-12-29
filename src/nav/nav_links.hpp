// Special ways on top of the grid: which of them an agent may take, and the steps
// a found route consists of.
#pragma once

#include "nav_world.hpp"

#include <vector>

namespace dainav {

Edges link_edges(const dai_nav &nav, const dai_nav_agent *agent);

// The corners of a route, straightened between its links.
std::vector<dai_nav_step> steps_of(const dai_nav &nav, const Route &route);

// The goal itself where its own cell was reached, not the cell's centre.
void end_at(const Grid &grid, int goal, dai_vec3 to, std::vector<dai_nav_step> *way);

}  // namespace dainav
