#include "noise.hpp"

#include <cmath>

namespace daimodel {

namespace {

double fade(double t) { return t * t * t * (t * (t * 6 - 15) + 10); }

/* Dot product with one of the twelve cube edge directions (Perlin's set):
 * cheap and without the axis bias of random gradients. */
double corner(int ix, int iy, int iz, V3 d, uint32_t seed) {
    switch (hash3(ix, iy, iz, seed) % 12u) {
    case 0: return d.x + d.y;
    case 1: return -d.x + d.y;
    case 2: return d.x - d.y;
    case 3: return -d.x - d.y;
    case 4: return d.x + d.z;
    case 5: return -d.x + d.z;
    case 6: return d.x - d.z;
    case 7: return -d.x - d.z;
    case 8: return d.y + d.z;
    case 9: return -d.y + d.z;
    case 10: return d.y - d.z;
    default: return -d.y - d.z;
    }
}

double mix(double a, double b, double t) { return a + (b - a) * t; }

} // namespace

uint32_t hash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = seed * 374761393u + static_cast<uint32_t>(x) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u + static_cast<uint32_t>(y) * 2246822519u;
    h = (h ^ (h >> 15)) * 2654435761u + static_cast<uint32_t>(z) * 3266489917u;
    h = (h ^ (h >> 16)) * 2246822519u;
    return h ^ (h >> 13);
}

double hash01(uint32_t value) {
    uint32_t h = (value ^ 0x5bd1e995u) * 2654435761u;
    return static_cast<double>((h ^ (h >> 15)) & 0xffffffu) / 16777215.0;
}

double gradient_noise(V3 p, uint32_t seed) {
    const int ix = static_cast<int>(std::floor(p.x));
    const int iy = static_cast<int>(std::floor(p.y));
    const int iz = static_cast<int>(std::floor(p.z));
    const V3 f = v3(p.x - ix, p.y - iy, p.z - iz);
    double plane[2];
    for (int k = 0; k < 2; ++k) {
        double line[2];
        for (int j = 0; j < 2; ++j) {
            const double a = corner(ix, iy + j, iz + k, v3(f.x, f.y - j, f.z - k), seed);
            const double b = corner(ix + 1, iy + j, iz + k, v3(f.x - 1, f.y - j, f.z - k), seed);
            line[j] = mix(a, b, fade(f.x));
        }
        plane[k] = mix(line[0], line[1], fade(f.y));
    }
    return mix(plane[0], plane[1], fade(f.z));
}

double fbm(V3 p, int octaves, uint32_t seed) {
    double sum = 0, amp = 0.5, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        sum += amp * gradient_noise(p, seed + static_cast<uint32_t>(o) * 101u);
        norm += amp;
        amp *= 0.5;
        p = mul(p, 2.03);   /* not exactly 2: avoids octaves lining up on the lattice */
    }
    return norm > 0 ? sum / norm : 0;
}

double ridged(V3 p, int octaves, uint32_t seed) {
    double sum = 0, amp = 0.5, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        const double n = 1.0 - std::fabs(gradient_noise(p, seed + static_cast<uint32_t>(o) * 131u));
        sum += amp * n * n;
        norm += amp;
        amp *= 0.5;
        p = mul(p, 2.11);
    }
    return norm > 0 ? sum / norm : 0;
}

Cell voronoi(V3 p, uint32_t seed) {
    const int ix = static_cast<int>(std::floor(p.x));
    const int iy = static_cast<int>(std::floor(p.y));
    const int iz = static_cast<int>(std::floor(p.z));
    Cell c;
    c.f1 = c.f2 = 1e9;
    for (int dz = -1; dz <= 1; ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const uint32_t h = hash3(ix + dx, iy + dy, iz + dz, seed);
                const V3 q = v3(ix + dx + hash01(h), iy + dy + hash01(h + 1), iz + dz + hash01(h + 2));
                const double d = length(sub(q, p));
                if (d < c.f1) { c.f2 = c.f1; c.f1 = d; c.id = h; c.point = q; }
                else if (d < c.f2) c.f2 = d;
            }
    return c;
}

double smoothstep(double lo, double hi, double x) {
    if (hi == lo) return x < lo ? 0.0 : 1.0;
    double t = (x - lo) / (hi - lo);
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    return t * t * (3 - 2 * t);
}

} // namespace daimodel
