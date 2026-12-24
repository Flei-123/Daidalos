// The photographed sky a scene names in its environment: loaded once, shown by
// the renderer, measured for sun and ambient light.
#include "game_state.hpp"

#include "dai_sky.h"

namespace daigame {
namespace {

bool load(const std::string &path, dailight::PhotoSky *out) {
    size_t size = 0;
    void *bytes = dai_vfs_read(("assets/" + path).c_str(), &size);
    std::string error = bytes ? "" : dai_vfs_last_error();
    const bool ok = bytes && dailight::read_photo_sky(static_cast<const uint8_t *>(bytes), size, out, &error);
    if (bytes) dai_vfs_free(bytes);
    if (!ok) log("sky '%s': %s", path.c_str(), error.c_str());
    return ok;
}

void show(dailight::PhotoSky *sky) {
    dai_renderer *r = state().renderer;
    if (dai_render_sky_picture(r, sky->texels.data(), sky->w, sky->h) != DAI_OK) log("sky: %s", dai_render_last_error(r));
    sky->texels = std::vector<uint32_t>();
}

float brightness(const dai_vec3 &c) { return 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z; }
dai_vec3 times(const dai_vec3 &c, float k) { return dai_vec3{ c.x * k, c.y * k, c.z * k }; }

}  // namespace

// The one the environment names, or null.
const dailight::PhotoSky *photo_sky(const dai_environment &env) {
    WornSky &worn = state().sky;
    if (!state().renderer) return nullptr;
    if (worn.path != env.sky_picture) {
        release_sky();
        worn.path = env.sky_picture;
        worn.loaded = !worn.path.empty() && load(worn.path, &worn.sky);
        if (worn.loaded) show(&worn.sky);
    }
    return worn.loaded ? &worn.sky : nullptr;
}

void light_from_sky(const dailight::PhotoSky &sky, SceneLight *light) {
    const float PI = 3.14159265f;
    dai_environment &env = light->environment;
    env.sky = times(sky.light.sky_color, env.sky_brightness);
    env.ground = times(sky.light.ground_color, env.sky_brightness);
    light->brightest_sky = sky.brightest;
    light->dome = sky.dome;
    light->dome.brightness = env.sky_brightness;
    light->dome.turn = env.sky_turn;
    if (light->sun.found || !sky.light.has_sun) return;
    const float strength = brightness(sky.light.sun_color);
    light->sun.to_sun = dailight::turned_sky(sky.light.sun_direction, env.sky_turn);
    light->sun.color = times(sky.light.sun_color, 1.0f / strength);
    light->sun.intensity = strength / PI * env.sky_brightness;
}

void release_sky() {
    State &g = state();
    if (g.renderer) dai_render_sky_picture(g.renderer, nullptr, 0, 0);
    g.sky = WornSky();
}

}  // namespace daigame
