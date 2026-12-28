// Eyes that get used to the light: the exposure follows how bright it is where
// they are, slowly into the dark and fast into the light (kit.eyes).
#ifndef DAI_GAME_EYES_HPP
#define DAI_GAME_EYES_HPP

#include "dai_doc.h"

#include <cstdint>
#include <vector>

namespace daigame {

// Everything that starts over with a run.
struct EyesRun {
    dai_node node = DAI_INVALID_NODE;   // whose eyes, none = off
    float    strength = 1;
    float    dark_seconds = 5, bright_seconds = 0.6f;
    bool     in_films = false;
    float    gain = 1;                  // of the exposure
    bool     settled = false;           // starts adapted, then follows
    std::vector<dai_node> lamps;
    int64_t  scanned = -1;              // tick
};

void update_eyes();
// What the exposure is multiplied with; 1 when off.
float eyes_gain();
void eyes_digest(uint64_t *hash);

}  // namespace daigame

#endif
