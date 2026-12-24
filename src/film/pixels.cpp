#include "pixels.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const int ENCODE_SHIFT = 4;     // 16 bit linear light into a table of 4096

struct Tables {
    uint16_t linear[256];
    uint8_t srgb[65536 >> ENCODE_SHIFT];

    Tables() {
        for (int i = 0; i < 256; ++i) {
            const double v = i / 255.0;
            const double light = v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
            linear[i] = (uint16_t)std::lround(light * 65535);
        }
        // every byte has its own entry, so one picture averaged alone is unchanged
        int byte = 0;
        for (int i = 0; i < (65536 >> ENCODE_SHIFT); ++i) {
            const int light = (i << ENCODE_SHIFT) + (1 << (ENCODE_SHIFT - 1));
            while (byte < 255 && light > (linear[byte] + linear[byte + 1]) / 2) ++byte;
            srgb[i] = (uint8_t)byte;
        }
        for (int i = 0; i < 256; ++i) srgb[linear[i] >> ENCODE_SHIFT] = (uint8_t)i;
    }
};

const Tables &tables() {
    static const Tables t;
    return t;
}

}  // namespace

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
    const uint8_t *srgb = tables().srgb;
    out->resize(sum_.size());
    for (size_t i = 0; i < sum_.size(); ++i) (*out)[i] = srgb[(sum_[i] / std::max(1u, count_)) >> ENCODE_SHIFT];
}

void fade(Picture *picture, float level) {
    const uint32_t scale = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, level)) * 256);
    if (scale >= 256) return;
    for (uint8_t &v : *picture) v = (uint8_t)((v * scale) >> 8);
}

void crossfade(const Picture &under, const Picture &over, float weight, Picture *out) {
    const uint32_t w = (uint32_t)std::lround(std::min(1.0f, std::max(0.0f, weight)) * 256);
    out->resize(over.size());
    for (size_t i = 0; i < over.size(); ++i) (*out)[i] = (uint8_t)((under[i] * (256 - w) + over[i] * w) >> 8);
}

}  // namespace daifilm
