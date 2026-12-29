// The words of the film language and the numbers behind them: what a cameraman
// knows by heart, as tables.
#ifndef DAI_FILM_DIRECTION_VOCABULARY_HPP
#define DAI_FILM_DIRECTION_VOCABULARY_HPP

#include "spec.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

struct SizeRule {
    const char *name;
    float person;           // picture height as a part of a person's height
    float thing;            // the same for anything without a head
    float heads;            // at least this many head heights, so a big head still fits
    float lens;             // mm, when the shot names none
    float blur;             // depth of field, 0 = everything sharp
};
const SizeRule &rule_of(Size size);

struct LampRule {
    float azimuth;          // degrees from the camera's side of the subject, + towards the key side
    float elevation;        // degrees above the subject
    float distance;         // metres for a standing person
    float width, height;    // metres
    float power;            // of the key; fill lamps are divided by the ratio
    bool fill;
    float r, g, b;
};

struct LightStyle {
    const char *name;
    float ratio;            // key to fill, when the shot names none
    std::vector<LampRule> lamps;
};
const std::vector<LightStyle> &light_styles();

bool size_named(const std::string &name, Size *out);
bool height_named(const std::string &name, Height *out);
bool motion_named(const std::string &name, Motion *out);
bool angle_named(const std::string &name, float *degrees);
bool color_named(const std::string &name, float rgb[3]);
int light_style_named(const std::string &name);         // -1: none
// "a, b or c" of the words a table knows, for error messages.
std::string size_words();
std::string height_words();
std::string motion_words();
std::string angle_words();
std::string style_words();

}  // namespace direction
}  // namespace daifilm

#endif
