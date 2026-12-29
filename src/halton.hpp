// Numbers of 0..1 that fill the range evenly however many of them are taken; the
// bases of two rows used together share no divisor.
#ifndef DAI_HALTON_HPP
#define DAI_HALTON_HPP

#include <cstdint>

inline float halton(uint32_t index, uint32_t base) {
    float result = 0.0f, part = 1.0f;
    for (; index; index /= base) {
        part /= (float)base;
        result += part * (float)(index % base);
    }
    return result;
}

#endif
