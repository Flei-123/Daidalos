#pragma once

#include "tentacle.hpp"

namespace daigame {

// The scene's shapes within the arm's length, without the node's own, other tentacles'
// and those of the nodes in `through`.
daifigure::Obstacles tentacle_obstacles(dai_node node, const Tentacle &tentacle, const daifigure::Base &base,
                                        const std::vector<dai_node> &through);

}  // namespace daigame
