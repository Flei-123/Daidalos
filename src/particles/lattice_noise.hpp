// Smooth noise out of whole numbers only, so it is the same on every machine.
#ifndef DAI_PARTICLES_LATTICE_NOISE_HPP
#define DAI_PARTICLES_LATTICE_NOISE_HPP

#include <cmath>
#include <cstdint>

namespace daiparticles {

inline float lattice(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFF) / 16777215.0f;
}

inline float mix(float a, float b, float t) { return a + (b - a) * t; }

// 0..1
inline float smooth_noise(float x, float y, float z) {
    const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
    const int ix = (int)fx, iy = (int)fy, iz = (int)fz;
    float u = x - fx, v = y - fy, w = z - fz;
    u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v); w = w * w * (3 - 2 * w);
    const auto plane = [&](int k) {
        return mix(mix(lattice(ix, iy, k), lattice(ix + 1, iy, k), u),
                   mix(lattice(ix, iy + 1, k), lattice(ix + 1, iy + 1, k), u), v);
    };
    return mix(plane(iz), plane(iz + 1), w);
}

// Around 0.5, each octave twice as fine and half as strong.
inline float layered_noise(float x, float y, float z, int octaves) {
    float sum = 0, weight = 0.5f, all = 0;
    for (int i = 0; i < octaves; ++i) {
        sum += weight * smooth_noise(x, y, z);
        all += weight;
        weight *= 0.5f;
        x = x * 2.03f + 17.1f; y = y * 2.03f + 5.3f; z = z * 2.03f + 9.7f;
    }
    return sum / all;
}

}  // namespace daiparticles

#endif
