// The last two ticks of the running game as they were drawn, for a film: it shows the
// moments that lie between them. A game that is played keeps none and pays nothing.
#ifndef DAI_GAME_BETWEEN_TICKS_HPP
#define DAI_GAME_BETWEEN_TICKS_HPP

#include "between/blend.hpp"
#include "dai_doc.h"

#include <unordered_map>
#include <vector>

namespace daigame {

struct KeptTicks {
    int kept = 0;                                       // 0, 1 (only `after`) or 2
    daibetween::Drawn before, after, shown;
    std::vector<dai_node> watched;                      // whose places are asked for
    std::unordered_map<dai_node, daibetween::Pose> places_before, places_after;
    float alpha = 1;                                    // what show_between() said
};

// What the next frame draws, into State::instances and State::joints: the scene as it
// stands or, once a tick is kept, what lies between two of them. Returns how many.
uint32_t things_to_draw(float alpha);

}  // namespace daigame

#endif
