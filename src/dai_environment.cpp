// The surroundings of a scene as text. No renderer in here: the document checks
// what it loads, and the light baker reads the same line the game shows.

#include "dai_environment.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {

struct Field {
    const char *key;
    dai_vec3 dai_environment::*color;
    float dai_environment::*number;
};

const Field kFields[] = {
    { "sky", &dai_environment::sky, nullptr },
    { "ground", &dai_environment::ground, nullptr },
    { "ambient", nullptr, &dai_environment::ambient },
    { "exposure", nullptr, &dai_environment::exposure },
    { "shadow_extent", nullptr, &dai_environment::shadow_extent },
    { "fog", nullptr, &dai_environment::fog },
    { "fog_color", &dai_environment::fog_color, nullptr },
    { "ground_fog", nullptr, &dai_environment::ground_fog },
    { "ground_fog_height", nullptr, &dai_environment::ground_fog_height },
    { "wet", nullptr, &dai_environment::wet },
    { "touch_sound", nullptr, &dai_environment::touch_sound },
    { "touch_effect", nullptr, &dai_environment::touch_effect },
    { "rain", nullptr, &dai_environment::rain },
    { "sky_turn", nullptr, &dai_environment::sky_turn },
    { "sky_brightness", nullptr, &dai_environment::sky_brightness },
};

// `count` numbers separated by commas and nothing else.
bool parse_numbers(const char *text, float *out, int count) {
    for (int i = 0; i < count; ++i) {
        char *end = nullptr;
        out[i] = std::strtof(text, &end);
        if (end == text || !std::isfinite(out[i]) || out[i] < 0.0f) return false;
        if (*end != (i + 1 < count ? ',' : '\0')) return false;
        text = end + 1;
    }
    return true;
}

bool set_picture(dai_environment *env, const char *path) {
    if (std::strlen(path) >= sizeof(env->sky_picture)) return false;
    std::snprintf(env->sky_picture, sizeof(env->sky_picture), "%s", path);
    return true;
}

bool set_field(dai_environment *env, const std::string &key, const char *value) {
    if (key == "sky_picture") return set_picture(env, value);
    for (const Field &f : kFields) {
        if (key != f.key) continue;
        if (f.number) return parse_numbers(value, &(env->*f.number), 1);
        float rgb[3];
        if (!parse_numbers(value, rgb, 3)) return false;
        env->*f.color = dai_vec3{ rgb[0], rgb[1], rgb[2] };
        return true;
    }
    return false;
}

} // namespace

extern "C" {

dai_environment dai_environment_default(void) {
    dai_environment env{};
    env.sky = dai_vec3{ 0.24f, 0.40f, 0.72f };
    env.ground = dai_vec3{ 0.26f, 0.24f, 0.20f };
    env.ambient = 0.38f;
    env.exposure = 0.45f;
    env.shadow_extent = 24.0f;
    env.fog = 0.0022f;
    env.fog_color = dai_vec3{ 0.55f, 0.63f, 0.74f };
    env.ground_fog_height = 1.0f;
    env.sky_brightness = 1.0f;
    env.touch_sound = 1.0f;
    env.touch_effect = 1.0f;
    return env;
}

int dai_environment_parse(const char *text, dai_environment *env, char *err, size_t err_size) {
    if (!text || !env) return 0;
    dai_environment parsed = *env;
    bool ambient_named = false;
    const char *const separators = " \t\r\n";
    for (const char *at = text + std::strspn(text, separators); *at; at += std::strspn(at, separators)) {
        const std::string pair(at, std::strcspn(at, separators));
        at += pair.size();
        const size_t eq = pair.find('=');
        if (eq == std::string::npos || !set_field(&parsed, pair.substr(0, eq), pair.c_str() + eq + 1)) {
            if (err && err_size) std::snprintf(err, err_size, "environment not understood: '%s'", pair.c_str());
            return 0;
        }
        ambient_named |= pair.compare(0, eq, "ambient") == 0;
    }
    if (parsed.sky_picture[0] && !ambient_named) parsed.ambient = 1.0f;     // the picture is the light, as it is
    *env = parsed;
    return 1;
}

} // extern "C"
