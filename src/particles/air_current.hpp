// Eddies in the wind that carries particles.
#ifndef DAI_PARTICLES_AIR_CURRENT_HPP
#define DAI_PARTICLES_AIR_CURRENT_HPP

#include "daidalos.h"

#include <cmath>

namespace daiparticles {

// Speed of the air at a place and time, about 1 on average. Sums of ABC flows: each
// is free of sources by construction, so smoke swirls and never piles up in a spot,
// and it costs a few sines where the curl of a noise would cost dozens of lookups.
inline dai_vec3 air_current(const dai_vec3 &at, float seconds, float eddy_size) {
    const int OCTAVES = 3;
    const float FINER = 2.13f, WEAKER = 0.55f, TURNING = 0.9f;
    float scale = 6.2831853f / eddy_size, strength = 0.6f;
    dai_vec3 p = at, sum{ 0, 0, 0 };
    for (int i = 0; i < OCTAVES; ++i) {
        const float t = seconds * TURNING * (float)(i + 1) + (float)i * 1.7f;
        const float x = p.x * scale + t, y = p.y * scale - 0.7f * t, z = p.z * scale + 0.4f * t;
        sum.x += strength * (std::sin(z) + std::cos(y));
        sum.y += strength * (std::sin(x) + std::cos(z));
        sum.z += strength * (std::sin(y) + std::cos(x));
        p = dai_vec3{ p.z, p.x, p.y };      // or the octaves would lie on one grid
        scale *= FINER;
        strength *= WEAKER;
    }
    return sum;
}

}  // namespace daiparticles

#endif
