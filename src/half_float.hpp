// 16 bit floats as graphics cards read them.
#ifndef DAI_HALF_FLOAT_HPP
#define DAI_HALF_FLOAT_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

inline uint16_t half_float(float v) {
    const bool negative = v < 0;
    const float a = std::min(std::fabs(v), 65504.0f);
    if (a < 6.1035156e-5f) return (uint16_t)((negative ? 0x8000 : 0) | (int)std::lround(a * 16777216.0f));
    int exponent;
    const float m = std::frexp(a, &exponent);        // 0.5..1
    const int bits = ((exponent + 14) << 10) + (int)std::lround((m * 2 - 1) * 1024.0f);   // a carry is right too
    return (uint16_t)((negative ? 0x8000 : 0) | bits);
}

// Many at once, as arithmetic the compiler turns into vector code: a sea fills half a
// million of them for every picture.
inline void half_floats(const float *in, uint16_t *out, size_t count) {
    const float TO_HALF_EXPONENT = 1.92592994e-34f;     // 2^-112, the distance of the two exponents
    for (size_t i = 0; i < count; ++i) {
        uint32_t sign, bits;
        std::memcpy(&sign, &in[i], 4);
        const float small = std::min(std::fabs(in[i]), 65504.0f) * TO_HALF_EXPONENT;
        std::memcpy(&bits, &small, 4);
        out[i] = (uint16_t)(((bits + 0x1000u) >> 13) | ((sign >> 16) & 0x8000u));
    }
}

#endif
