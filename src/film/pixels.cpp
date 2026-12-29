#include "pixels.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
static const uint32_t FINE = FINE_STEPS;

// Rounds up or down by chance, in proportion to what lies between two bytes: a
// plain rounding draws bands into dark gradients. The chance depends on the
// place alone, so equal pictures stay equal and the noise does not flicker.
uint8_t to_byte(uint32_t fine, size_t place) {
    uint32_t chance = (uint32_t)place * 0x9E3779B1u;
    chance = (chance ^ (chance >> 15)) * 0x85EBCA77u;
    return (uint8_t)((fine + (chance >> 24)) / FINE);
}

Picture without_alpha(const std::vector<uint8_t> &rgba) {
    Picture out(rgba.size() / 4 * 3);
    for (size_t i = 0, o = 0; i < rgba.size(); i += 4, o += 3) {
        out[o] = rgba[i];
        out[o + 1] = rgba[i + 1];
        out[o + 2] = rgba[i + 2];
    }
    return out;
}

void fade(Picture *picture, float level, const float *colour) {
    const uint32_t scale = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, level)) * FINE);
    if (scale >= FINE) return;
    uint32_t mixed[3];
    for (int c = 0; c < 3; ++c)
        mixed[c] = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, colour[c])) * 255) * (FINE - scale);
    for (size_t i = 0; i < picture->size(); ++i) (*picture)[i] = to_byte((*picture)[i] * scale + mixed[i % 3], i);
}

void crossfade(const Picture &under, const Picture &over, float weight, Picture *out) {
    const uint32_t w = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, weight)) * FINE);
    out->resize(over.size());
    for (size_t i = 0; i < over.size(); ++i) (*out)[i] = to_byte(under[i] * (FINE - w) + over[i] * w, i);
}

}  // namespace daifilm
