// The options of one sound start, shared by the `audio` and `voice` globals.
#ifndef DAI_SCRIPT_AUDIO_OPTIONS_HPP
#define DAI_SCRIPT_AUDIO_OPTIONS_HPP

#include "dai_script.h"
#include "dai_script_internal.hpp"

#include <string>

namespace daiscript {

constexpr double NO_NODE = -1.0;

// The request with the strings it points into; do not copy after filling.
struct SoundRequest {
    dai_script_sound sound{ nullptr, 1.0, 1.0, nullptr, nullptr, nullptr, NO_NODE };
    double pos[3] = { 0, 0, 0 };
    std::string bus, group, value;
};

void read_vec3(JSContext *ctx, JSValueConst array, double *xyz);
// False: not an option of a sound, or a value it cannot take.
bool read_option(JSContext *ctx, const char *key, JSValueConst value, SoundRequest *request);

}  // namespace daiscript

#endif
