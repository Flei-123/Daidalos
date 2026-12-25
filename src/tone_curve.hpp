// Display colours back to scene light after exposure, for what must reach the
// screen in its own colours: the clear colour and displays. The exact inverse of
// shaders/include/tone_curve.glsl - change them together.
#ifndef DAI_TONE_CURVE_HPP
#define DAI_TONE_CURVE_HPP

#include "dai_effects.h"

#include <algorithm>
#include <cmath>

namespace daitone {

const float GAMMA = 2.2f;

// Channel by channel: a quadratic in the light.
inline float aces_light(float y) {
    const float a = 2.51f, b = 0.03f, c = 2.43f, d = 0.59f, e = 0.14f;
    const float qa = y * c - a, qb = y * d - b, qc = y * e;
    return std::max((-qb - std::sqrt(std::max(qb * qb - 4.0f * qa * qc, 0.0f))) / (2.0f * qa), 0.0f);
}

// Khronos PBR Neutral, the inverse its authors publish.
inline void neutral_light(float color[3]) {
    const float START = 0.76f, ROOM = 1.0f - START, DESATURATION = 0.15f, BRIGHTEST = 0.999f;
    const float peak = std::min(std::max({ color[0], color[1], color[2] }), BRIGHTEST);
    if (peak > START) {
        const float light = ROOM * ROOM / (1.0f - peak) - ROOM + START;
        const float whitened = DESATURATION * (light - peak) + 1.0f;
        for (int i = 0; i < 3; ++i)
            color[i] = std::max((color[i] + (1.0f / whitened - 1.0f) * peak) * whitened * light / peak, 0.0f);
    }
    const float darkest = std::min({ color[0], color[1], color[2] });
    const float x = std::sqrt(darkest / 6.25f);
    const float offset = darkest < 0.04f ? x - darkest : 0.04f;
    for (int i = 0; i < 3; ++i) color[i] += offset;
}

inline void light_of_display(int curve, const float shown[3], float light[3]) {
    for (int i = 0; i < 3; ++i) light[i] = std::pow(std::min(std::max(shown[i], 0.0f), 1.0f), GAMMA);
    if (curve == DAI_TONE_NEUTRAL) return neutral_light(light);
    for (int i = 0; i < 3; ++i) light[i] = aces_light(light[i]);
}

} // namespace daitone

#endif
