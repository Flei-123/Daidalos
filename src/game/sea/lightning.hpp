// When and where lightning strikes, how bright it is at a moment, and when its thunder
// arrives. Numbers only: no scene, no renderer.
#ifndef DAI_GAME_LIGHTNING_HPP
#define DAI_GAME_LIGHTNING_HPP

#include "dai_doc.h"

#include <cstdint>

namespace daigame {

struct Strike {
    double seconds = 0;             // since the run began
    float x = 0, z = 0;             // of the world
    uint32_t seed = 0;
    bool heard = false;
};

const float SPEED_OF_SOUND = 343.0f;    // metres per second

// 0..1 out of a number, the same on every machine.
float chance(uint32_t seed, uint32_t which);

// Time is cut into cells that hold one strike or none. Asked once per tick with the
// time the tick covers: true when a strike begins in it.
bool strike_between(double from, double to, float per_minute, uint32_t seed, dai_vec3 around, Strike *out);

// Several flashes within half a second; 1 = the first one at its peak.
float strike_brightness(const Strike &strike, double seconds);
// How long a strike can be seen.
const double STRIKE_SECONDS = 1.1;

}  // namespace daigame

#endif
