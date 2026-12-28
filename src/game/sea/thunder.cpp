// The sound of a strike: events "thunder_near", "thunder" and "thunder_far" of the
// project's bank, as late as the way from there takes. A bank without them stays silent.
#include "sea.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float NEAR_UP_TO = 900, FAR_FROM = 2800;      // metres
const float HEARD_FROM = 12;        // metres beside the ear: a bank's own distances end long before a storm does

const char *event_of(float metres) {
    return metres < NEAR_UP_TO ? "thunder_near" : metres < FAR_FROM ? "thunder" : "thunder_far";
}

float loudness(float metres) { return std::min(1.0f, 0.25f + 0.85f * std::exp(-metres / 2200.0f)); }

}  // namespace

void sound_thunder(std::vector<Strike> *strikes, double now) {
    State &g = state();
    const dai_vec3 ear = g.has_viewer ? g.viewer : game_camera().eye;
    for (Strike &s : *strikes) {
        const float x = s.x - ear.x, z = s.z - ear.z, metres = std::max(1.0f, std::hypot(x, z));
        if (s.heard || now < s.seconds + metres / SPEED_OF_SOUND) continue;
        s.heard = true;
        const dai_vec3 at{ ear.x + x / metres * HEARD_FROM, ear.y + 4, ear.z + z / metres * HEARD_FROM };
        sound_at(Heard{ run_tick(), event_of(metres), loudness(metres), 0.92f + 0.16f * chance(s.seed, 40), at });
    }
}

}  // namespace daigame
