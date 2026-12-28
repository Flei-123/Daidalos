// The power grid of the running scene (docs/POWER.md): which nodes are on it,
// one tick of it, and what a dark node no longer shows. One input for every
// consumer: powered(node), and powerChanged() for its behaviours.
#ifndef DAI_GAME_POWER_HPP
#define DAI_GAME_POWER_HPP

#include "power_grid.hpp"

#include "dai_doc.h"
#include "dai_render.h"

#include <vector>

namespace daigame {

// Everything that starts over with a run.
struct PowerRun {
    daipower::Memories memory;
    std::vector<dai_node> parts;        // nodes on the grid
    std::vector<dai_node> hangers;      // and nodes below one, which share its fate
    std::vector<dai_node> feed_of;      // per hanger, the part it hangs on
    int64_t scanned = -1;               // tick
};

void update_power();
// 0 = dark .. 1; nodes the grid does not know are 1. A node below a part shares it.
float power_level(dai_node node);
bool node_powered(dai_node node);
// Takes the dark lamps out of the list and dims the flickering ones.
void power_lamps(std::vector<dai_light> *lamps, std::vector<dai_node> *owners);
// Glowing surfaces of dark nodes stop glowing.
void power_surfaces();
// Mixes the grid into the run's checksum.
void power_digest(uint64_t *hash);

}  // namespace daigame

#endif
