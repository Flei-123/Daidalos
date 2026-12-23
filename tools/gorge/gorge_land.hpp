// The shape of the gorge: one deterministic height function. Meshes, placement
// and (later) terrain and collision all sample it, so they cannot disagree.
#ifndef DAI_GORGE_LAND_HPP
#define DAI_GORGE_LAND_HPP

#include <cmath>
#include <cstdint>

namespace gorge {

const float kWaterLevel = 0.0f;
const uint32_t kLandSamples = 513;        // 1 m apart
const float kHalfWidth = 256.0f;          // terrain spans x in [-256, 256]
const float kNearZ = 40.0f, kFarZ = -472.0f;

inline float hash01(int x, int z) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFFFu) / (float)0xFFFFFF;
}

inline float smooth(float a, float b, float x) {
    float t = (x - a) / (b - a);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

inline float value_noise(float x, float z) {
    int ix = (int)std::floor(x), iz = (int)std::floor(z);
    float fx = x - ix, fz = z - iz;
    float u = fx * fx * (3 - 2 * fx), v = fz * fz * (3 - 2 * fz);
    float a = hash01(ix, iz), b = hash01(ix + 1, iz), c = hash01(ix, iz + 1), d = hash01(ix + 1, iz + 1);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

inline float fbm(float x, float z) {
    float sum = 0, amp = 0.5f;
    for (int i = 0; i < 4; ++i, amp *= 0.5f, x *= 2.03f, z *= 2.03f) sum += amp * value_noise(x, z);
    return sum;
}

inline float centre_x(float z) { return 16.0f * std::sin(z * 0.017f); }
inline float lake_half_width(float z) { return 27.0f + 9.0f * std::sin(z * 0.029f + 1.3f); }

// Lake bed below the water, a low forested bank, then steep rock walls.
inline float height(float x, float z) {
    float d = std::fabs(x - centre_x(z));
    float half = lake_half_width(z);
    float n = fbm(x * 0.045f, z * 0.045f);
    float bank = -6.0f + 8.5f * smooth(half - 9.0f, half + 5.0f, d) + 2.0f * (n - 0.5f);
    float tall = 34.0f + 30.0f * fbm(x * 0.02f, z * 0.02f);
    // the far end closes, so the view runs into rock and not off the map
    float wall = tall * std::fmax(smooth(half + 9.0f, half + 34.0f, d + 14.0f * (n - 0.5f)),
                                  smooth(-385.0f, -440.0f, z + 30.0f * (n - 0.5f)));
    float ledges = 3.0f * smooth(0.35f, 0.65f, value_noise(x * 0.11f, z * 0.11f)) * smooth(2.0f, 8.0f, wall);
    return bank + wall + ledges;
}

} // namespace gorge

#endif
