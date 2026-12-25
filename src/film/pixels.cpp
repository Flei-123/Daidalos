#include "pixels.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const uint32_t FINE = FINE_STEPS;

struct Tables {
    uint16_t linear[256];
    uint16_t srgb[65536];       // in 1/FINE of a byte

    Tables() {
        for (int i = 0; i < 256; ++i) {
            const double v = i / 255.0;
            const double light = v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
            linear[i] = (uint16_t)std::lround(light * 65535);
        }
        for (int byte = 0; byte < 255; ++byte) {
            const int low = linear[byte], high = linear[byte + 1];
            for (int light = low; light < high; ++light)
                srgb[light] = (uint16_t)(byte * FINE + (light - low) * FINE / (high - low));
        }
        srgb[65535] = 255 * FINE;
    }
};

const Tables &tables() {
    static const Tables t;
    return t;
}

}  // namespace

// Rounds up or down by chance, in proportion to what lies between two bytes: a
// plain rounding draws bands into dark gradients. The chance depends on the
// place alone, so equal pictures stay equal and the noise does not flicker.
uint8_t to_byte(uint32_t fine, size_t place) {
    uint32_t chance = (uint32_t)place * 0x9E3779B1u;
    chance = (chance ^ (chance >> 15)) * 0x85EBCA77u;
    return (uint8_t)((fine + (chance >> 24)) / FINE);
}

void Average::start(size_t pixels) {
    sum_.assign(pixels * 3, 0);
    count_ = 0;
}

void Average::add(const std::vector<uint8_t> &rgba) {
    const uint16_t *linear = tables().linear;
    for (size_t i = 0, o = 0; o < sum_.size(); i += 4, o += 3) {
        sum_[o] += linear[rgba[i]];
        sum_[o + 1] += linear[rgba[i + 1]];
        sum_[o + 2] += linear[rgba[i + 2]];
    }
    ++count_;
}

void Average::finish(Picture *out) const {
    const uint16_t *srgb = tables().srgb;
    out->resize(sum_.size());
    for (size_t i = 0; i < sum_.size(); ++i) (*out)[i] = to_byte(srgb[sum_[i] / std::max(1u, count_)], i);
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
