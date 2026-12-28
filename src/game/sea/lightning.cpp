#include "lightning.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const double CELL = 1.5;            // seconds
const float NEAREST = 350, FARTHEST = 6500;     // metres
const int FLASHES = 5;
const float FLASH_LASTS = 0.055f, GLOW_LASTS = 0.22f;       // seconds until a third is left
const float GLOW = 0.16f;           // of what stays after the flashes

}  // namespace

float chance(uint32_t seed, uint32_t which) {
    uint32_t v = seed * 374761393u + which * 2654435761u + 0x9e3779b9u;
    v = (v ^ (v >> 15)) * 2246822519u;
    v = (v ^ (v >> 13)) * 3266489917u;
    return (float)((v ^ (v >> 16)) >> 8) / 16777216.0f;
}

bool strike_between(double from, double to, float per_minute, uint32_t seed, dai_vec3 around, Strike *out) {
    const uint32_t cell = (uint32_t)(to / CELL);
    const uint32_t own = seed * 7919u + cell;
    if (chance(own, 0) >= per_minute / 60.0f * (float)CELL) return false;
    const double when = ((double)cell + 0.9 * (double)chance(own, 1)) * CELL;
    if (when <= from || when > to) return false;
    const float turn = chance(own, 2) * 6.2831853f, share = chance(own, 3);
    const float away = NEAREST + (FARTHEST - NEAREST) * share * share;      // most of them near enough to matter
    *out = Strike{ when, around.x + std::cos(turn) * away, around.z + std::sin(turn) * away, own, false };
    return true;
}

float strike_brightness(const Strike &strike, double seconds) {
    const float age = (float)(seconds - strike.seconds);
    if (age < 0 || age > (float)STRIKE_SECONDS) return 0;
    float light = GLOW * std::exp(-age / GLOW_LASTS), begins = 0;
    for (int i = 0; i < FLASHES; ++i) {
        const float high = i == 0 ? 1.0f : 0.25f + 0.7f * chance(strike.seed, 10u + (uint32_t)i);
        if (age >= begins) light += (1 - GLOW) * high * std::exp(-(age - begins) / FLASH_LASTS);
        begins += 0.05f + 0.13f * chance(strike.seed, 20u + (uint32_t)i);
    }
    return std::min(light, 1.2f);
}

}  // namespace daigame
