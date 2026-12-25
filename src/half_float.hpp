// 16 bit floats as graphics cards read them.
#ifndef DAI_HALF_FLOAT_HPP
#define DAI_HALF_FLOAT_HPP

#include <algorithm>
#include <cmath>
#include <cstdint>

inline uint16_t half_float(float v) {
    const bool negative = v < 0;
    const float a = std::min(std::fabs(v), 65504.0f);
    if (a < 6.1035156e-5f) return (uint16_t)((negative ? 0x8000 : 0) | (int)std::lround(a * 16777216.0f));
    int exponent;
    const float m = std::frexp(a, &exponent);        // 0.5..1
    const int bits = ((exponent + 14) << 10) + (int)std::lround((m * 2 - 1) * 1024.0f);   // a carry is right too
    return (uint16_t)((negative ? 0x8000 : 0) | bits);
}

#endif
