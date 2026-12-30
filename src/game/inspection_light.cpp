// A neutral light for pictures that have to show what is there, however the
// scene is lit: a white dome, a sun from the viewer's side, nothing that dims.
#include "game_state.hpp"

#include "dai_baked_light.h"
#include "dai_weather.h"

#include <cmath>

namespace daigame {
namespace {

const float AMBIENT = 0.8f, SUN = 1.4f;
const float SUN_ABOVE_VIEW = 0.6f;     // so faces turned to the viewer still differ in shade

dai_vec3 sun_behind(const Camera &camera) {
    const dai_vec3 back{ camera.eye.x - camera.look.x, camera.eye.y - camera.look.y, camera.eye.z - camera.look.z };
    const float far = std::sqrt(back.x * back.x + back.y * back.y + back.z * back.z);
    if (far <= 0) return dai_vec3{ 0, 1, 0 };
    return dai_vec3{ back.x / far, back.y / far + SUN_ABOVE_VIEW, back.z / far };
}

}  // namespace

void set_inspection_light(bool on) {
    State &g = state();
    if (g.inspecting == on) return;
    g.inspecting = on;
    // Probes and baked light hold the scene's darkness. Dropped both ways: the
    // next picture takes them again.
    release_reflections();
    release_baked_light();
}

void light_for_inspection(const Camera &camera) {
    dai_renderer *r = state().renderer;
    const dai_vec3 white{ 1, 1, 1 }, floor_bounce{ 0.6f, 0.6f, 0.6f }, none{ 0, 0, 0 };
    dai_render_sun(r, sun_behind(camera), white, SUN);
    dai_render_ambient(r, white, floor_bounce, AMBIENT);
    dai_render_lights(r, nullptr, 0);
    dai_render_baked_light(r, nullptr);
    dai_render_exposure(r, 1.0f);
    dai_render_fog(r, 0.0f, none);
    dai_render_ground_fog(r, 0.0f, 0.0f);
    const dai_weather dry{ 0, 0, 0 };
    dai_render_weather(r, &dry);
    dai_render_postfx(r, nullptr);
}

}  // namespace daigame
