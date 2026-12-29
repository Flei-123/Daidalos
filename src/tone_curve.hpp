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

// Out of `channel` in the logarithm of light, 0..1 over all stops.
inline float film_curve_back(float channel) {
    const float GREY_AT = 10.0f / 16.5f, GREY_SHOWN = 0.548f, CONTRAST = 3.4f;
    const float rise = channel - GREY_SHOWN, bend = rise < 0 ? 1.5f : 1.8f, reach = rise < 0 ? 0.604628f : 0.491988f;
    const float room = std::max(1.0f - std::pow(std::fabs(rise) / reach, bend), 1e-4f);
    return std::min(std::max(rise / std::pow(room, 1.0f / bend) / CONTRAST + GREY_AT, 0.0f), 1.0f);
}

// AgX: mixes the channels, so all three at once.
inline void film_light(const float shown[3], float light[3]) {
    const float MIX[3][3] = { { 0.842479062f, 0.0784336f, 0.079223745f }, { 0.042328242f, 0.878468636f, 0.079166127f },
                              { 0.042375655f, 0.0784336f, 0.879142974f } };
    const float UNMIX[3][3] = { { 1.196879005f, -0.098020881f, -0.099029744f }, { -0.052896852f, 1.15190313f, -0.098961177f },
                                { -0.052971636f, -0.09804345f, 1.151073673f } };
    const float GREY = 0.18f, BELOW = 10.0f, STOPS = 16.5f;
    float mixed[3];
    for (int i = 0; i < 3; ++i) {
        const float channel = MIX[i][0] * shown[0] + MIX[i][1] * shown[1] + MIX[i][2] * shown[2];
        mixed[i] = GREY * std::exp2(film_curve_back(channel) * STOPS - BELOW);
    }
    for (int i = 0; i < 3; ++i)
        light[i] = std::max(UNMIX[i][0] * mixed[0] + UNMIX[i][1] * mixed[1] + UNMIX[i][2] * mixed[2], 0.0f);
}

inline void light_of_display(int curve, const float shown[3], float light[3]) {
    if (curve == DAI_TONE_FILM) {
        const float within[3] = { std::min(std::max(shown[0], 0.0f), 1.0f), std::min(std::max(shown[1], 0.0f), 1.0f),
                                  std::min(std::max(shown[2], 0.0f), 1.0f) };
        return film_light(within, light);
    }
    for (int i = 0; i < 3; ++i) light[i] = std::pow(std::min(std::max(shown[i], 0.0f), 1.0f), GAMMA);
    if (curve == DAI_TONE_NEUTRAL) return neutral_light(light);
    for (int i = 0; i < 3; ++i) light[i] = aces_light(light[i]);
}

} // namespace daitone

#endif
