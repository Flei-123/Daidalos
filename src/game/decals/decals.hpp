// Decals that behaviours lay while the game runs. They belong to the run, not to the document:
// a replay lays them again, a new scene begins without them.
#ifndef DAI_GAME_DECALS_HPP
#define DAI_GAME_DECALS_HPP

#include "dai_doc.h"

#include <cstdint>
#include <string>
#include <vector>

namespace daigame {

struct LaidDecal {
    uint32_t number = 0;
    std::string material;
    dai_node on = DAI_INVALID_NODE;         // what it sticks to, or the world
    dai_vec3 position{};                    // as seen from `on`
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_vec3 half_extent{ 0.5f, 0.5f, 0.1f };
    dai_vec3 color{ 1, 1, 1 };
    float opacity = 1;
    double born = 0;                        // seconds of the run
    double life = 0, fade = 1;              // seconds; life 0 = for good
};

struct LaidDecals {
    std::vector<LaidDecal> all;             // the oldest first
    uint32_t last_number = 0;
};

// How strong it shows `now`, 0 once it is gone.
float decal_strength(const LaidDecal &d, double now);
// Looks along `normal` out of the surface. Its top points up on walls and to -z on floors,
// turned by `turn` radians against the clock.
dai_quat decal_rotation(dai_vec3 normal, float turn);
// Sticks it to `on` where both are now; the oldest one makes room. Returns its number.
uint32_t lay_decal(LaidDecal d);
// Fades one out over `seconds`; false when there is none with this number.
bool wipe_decal(uint32_t number, double seconds);

}  // namespace daigame

#endif
