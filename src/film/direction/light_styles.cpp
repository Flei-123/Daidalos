// Lamp setups as on a set, placed around the subject relative to the camera.
#include "vocabulary.hpp"

namespace daifilm {
namespace direction {
namespace {

#define WARM 1.0f, 0.80f, 0.60f
#define NEUTRAL 1.0f, 0.96f, 0.91f
#define COOL 0.68f, 0.80f, 1.0f
#define MOON 0.50f, 0.66f, 1.0f

// azimuth, elevation, distance, width, height, power, fill, colour
const std::vector<LightStyle> STYLES = {
    { "soft", 2, { { 40, 30, 2.0f, 1.4f, 1.4f, 1.0f, false, NEUTRAL },
                   { -45, 10, 2.2f, 1.8f, 1.8f, 1.0f, true, NEUTRAL },
                   { 145, 40, 1.8f, 0.4f, 0.8f, 0.6f, false, NEUTRAL } } },
    { "hard", 4, { { 55, 40, 2.4f, 0.2f, 0.2f, 1.0f, false, NEUTRAL },
                   { -40, 10, 2.2f, 1.8f, 1.8f, 1.0f, true, COOL },
                   { 150, 40, 2.0f, 0.3f, 0.3f, 0.7f, false, NEUTRAL } } },
    { "rembrandt", 4, { { 50, 42, 1.9f, 0.6f, 0.6f, 1.0f, false, WARM },
                        { -35, 8, 2.2f, 1.6f, 1.6f, 1.0f, true, NEUTRAL },
                        { 150, 40, 1.8f, 0.3f, 0.9f, 0.6f, false, NEUTRAL } } },
    { "under", 8, { { 20, -38, 1.4f, 0.4f, 0.4f, 0.8f, false, NEUTRAL },
                    { -50, 20, 2.4f, 1.5f, 1.5f, 0.8f, true, COOL } } },
    { "rim", 8, { { 140, 32, 1.8f, 0.3f, 1.2f, 1.4f, false, COOL },
                  { -140, 32, 1.8f, 0.3f, 1.2f, 1.0f, false, COOL },
                  { 25, 15, 2.4f, 1.6f, 1.6f, 1.0f, true, NEUTRAL } } },
    { "window", 4, { { 78, 22, 2.2f, 1.4f, 1.8f, 1.1f, false, COOL },
                     { -50, 10, 2.4f, 1.8f, 1.8f, 1.1f, true, WARM } } },
    { "torch", 16, { { 8, -6, 1.3f, 0.12f, 0.12f, 0.8f, false, NEUTRAL } } },
    { "moon", 6, { { 115, 48, 4.0f, 0.5f, 0.5f, 1.0f, false, MOON },
                   { -55, 5, 1.8f, 0.3f, 0.3f, 0.5f, false, WARM },
                   { 10, 30, 3.0f, 2.0f, 2.0f, 1.0f, true, MOON } } },
    { "silhouette", 32, { { 178, 18, 2.2f, 2.6f, 2.2f, 1.6f, false, NEUTRAL } } },
};

}  // namespace

const std::vector<LightStyle> &light_styles() { return STYLES; }

int light_style_named(const std::string &name) {
    for (size_t i = 0; i < STYLES.size(); ++i)
        if (name == STYLES[i].name) return (int)i;
    return -1;
}

std::string style_words() {
    std::string out;
    for (size_t i = 0; i < STYLES.size(); ++i)
        out += std::string(i ? i + 1 == STYLES.size() ? " or " : ", " : "") + STYLES[i].name;
    return out;
}

}  // namespace direction
}  // namespace daifilm
