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

// smooth_noise() up a line: what lies around it is the same between two whole heights, so
// a walk in small steps reads the lattice only when it passes one.
class NoiseUp {
public:
    NoiseUp(float x, float z) : ix_((int)std::floor(x)), iz_((int)std::floor(z)), u_(eased(x - (float)ix_)), w_(eased(z - (float)iz_)) {}

    float at(float y) {
        const float floor = std::floor(y);
        const int iy = (int)floor;
        if (!known_ || iy != iy_) step_to(iy);
        return mix(below_, above_, eased(y - floor));
    }

private:
    static float eased(float t) { return t * t * (3 - 2 * t); }
    float level(int iy) const {
        return mix(mix(lattice(ix_, iy, iz_), lattice(ix_ + 1, iy, iz_), u_),
                   mix(lattice(ix_, iy, iz_ + 1), lattice(ix_ + 1, iy, iz_ + 1), u_), w_);
    }
    void step_to(int iy) {
        below_ = known_ && iy == iy_ + 1 ? above_ : level(iy);
        above_ = level(iy + 1);
        iy_ = iy;
        known_ = true;
    }

    int ix_, iz_, iy_ = 0;
    float u_, w_, below_ = 0, above_ = 0;
    bool known_ = false;
};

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
