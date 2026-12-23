// Arithmetic that gives the same bits on every machine. libm may round pow,
// exp, sin and cos differently from version to version, and one ulp is a
// different texture - so nothing in this folder calls them. sqrt, floor, frexp
// and ldexp are exact by IEEE 754. The folder is compiled with
// -ffp-contract=off for the same reason.
#ifndef DAI_DAITEX_MATH_HPP
#define DAI_DAITEX_MATH_HPP

#include <cmath>
#include <cstdint>

namespace daitex {

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth5(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }
inline float smoothstep(float lo, float hi, float x) {
    if (hi <= lo) return x < lo ? 0.0f : 1.0f;
    const float t = clamp01((x - lo) / (hi - lo));
    return t * t * (3.0f - 2.0f * t);
}

inline float powi(float base, int e) {
    float v = 1.0f;
    for (int i = 0; i < e; ++i) v *= base;
    return v;
}

inline int wrapi(int v, int n) { const int m = v % n; return m < 0 ? m + n : m; }

inline uint32_t hash_u32(uint32_t x) {
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

inline uint32_t hash2(int x, int y, uint32_t seed) {
    return hash_u32((uint32_t)x * 0x9E3779B1u ^ (uint32_t)y * 0x85EBCA6Bu ^
                    hash_u32(seed + 0x27D4EB2Fu));
}

/* [0,1) from the upper 24 bits, the ones the multiply mixes best. */
inline float unit(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
inline float hash01(int x, int y, uint32_t seed) { return unit(hash2(x, y, seed)); }

inline float log2_f(float x) {
    if (x <= 0.0f) return -126.0f;
    int e = 0;
    float m = std::frexp(x, &e);        /* m in [0.5,1) */
    m *= 2.0f; e -= 1;                  /* m in [1,2)   */
    const float t = (m - 1.0f) / (m + 1.0f), t2 = t * t;
    /* ln(m) = 2*(t + t^3/3 + t^5/5 + ...), |t| <= 1/3 */
    const float ln = 2.0f * t * (1.0f + t2 * (1.0f / 3.0f + t2 * (1.0f / 5.0f +
                     t2 * (1.0f / 7.0f + t2 * (1.0f / 9.0f)))));
    return (float)e + ln * 1.44269504f; /* 1/ln 2 */
}

inline float exp2_f(float y) {
    if (y < -126.0f) return 0.0f;
    if (y > 126.0f) y = 126.0f;
    const float fn = std::floor(y);
    const float z = (y - fn) * 0.69314718f;   /* ln 2; Taylor to z^7 below */
    const float s = 1.0f + z * (1.0f + z * (1.0f / 2.0f + z * (1.0f / 6.0f +
                    z * (1.0f / 24.0f + z * (1.0f / 120.0f + z * (1.0f / 720.0f +
                    z * (1.0f / 5040.0f)))))));
    return std::ldexp(s, (int)fn);
}

/* x^e for x >= 0, good to about 1e-4 - a fortieth of one 8 bit step. */
inline float pow_pos(float x, float e) {
    if (x <= 0.0f) return 0.0f;
    if (e == 1.0f) return x;
    if (e == 2.0f) return x * x;
    if (e == 0.5f) return std::sqrt(x);
    return exp2_f(e * log2_f(x));
}

} // namespace daitex

#endif
