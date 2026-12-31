// input.* and body.* for behaviours. Keys come from the window, from the
// scripted input of the agent tool, or both.
#include "game_state.hpp"

#include "dai_query.h"
#include "touch/touch.hpp"

#include <cstring>
#include "key_names.hpp"

#define DAI_VEHICLE_SYNC daigame::state().sync
#include "dai_vehicle_host.inl"

namespace daigame {
namespace {

static dai_body body_of(double id) {
    dai_entity ent = state().sync ? dai_doc_sync_entity(state().sync, (dai_node)(uint32_t)id) : 0;
    return (ent && state().scene) ? dai_scene_body(state().scene, ent) : 0;
}

bool held(const char *name) {
    uint32_t codes[2];
    const int n = name ? key_codes(name, codes) : 0;
    for (int i = 0; i < n; ++i)
        if (state().input.held.count(codes[i])) return true;
    return false;
}

static int sp_key(const char *name, void *) {
    return !cutscene_holds_input() && script_key_down(name) ? 1 : 0;
}

static int sp_get_vel(double id, double *xyz, void *) {
    if (!xyz) return 0;
    xyz[0] = xyz[1] = xyz[2] = 0.0;
    dai_body b = body_of(id);
    if (!b) return 0;
    dai_vec3 l{}, a{};
    if (dai_body_get_velocity(state().world, b, &l, &a) != DAI_OK) return 0;
    // Scripts steer relative to the floor, also in the air after leaving it.
    const dai_vec3 kept = ride_momentum((dai_node)(uint32_t)id);
    xyz[0] = l.x - kept.x; xyz[1] = l.y - kept.y; xyz[2] = l.z - kept.z;
    return 1;
}

static void sp_set_vel(double id, const double *xyz, void *) {
    dai_body b = body_of(id);
    if (!b || !xyz) return;
    dai_vec3 l{}, a{};
    dai_body_get_velocity(state().world, b, &l, &a);        // keep the spin
    const dai_vec3 kept = ride_momentum((dai_node)(uint32_t)id);
    dai_body_set_velocity(state().world, b,
                          dai_vec3{ (float)xyz[0] + kept.x, (float)xyz[1] + kept.y, (float)xyz[2] + kept.z }, a);
    note_steered(b);
    // only what physics simulates rides; a script also steers lifts this way
    dai_body_info info{};
    if (dai_body_get_info(state().world, b, &info) && info.motion == DAI_DYNAMIC)
        state().run.ride.riders[(dai_node)(uint32_t)id].figure = true;
}

static int sp_get_spin(double id, double *xyz, void *) {
    dai_vec3 linear{}, spin{};
    if (!body_of(id) || dai_body_get_velocity(state().world, body_of(id), &linear, &spin) != DAI_OK) return 0;
    xyz[0] = spin.x; xyz[1] = spin.y; xyz[2] = spin.z;
    return 1;
}

static void sp_set_spin(double id, const double *xyz, void *) {
    dai_vec3 linear{}, spin{};
    if (!body_of(id) || dai_body_get_velocity(state().world, body_of(id), &linear, &spin) != DAI_OK) return;
    dai_body_set_velocity(state().world, body_of(id), linear, { (float)xyz[0], (float)xyz[1], (float)xyz[2] });
}

static void sp_impulse(double id, const double *xyz, void *) {
    dai_body b = body_of(id);
    if (!b || !xyz) return;
    dai_body_add_impulse(state().world, b,
                         dai_vec3{ (float)xyz[0], (float)xyz[1], (float)xyz[2] });
}

// "Is there floor under me": a rider found a floor, or (as in the editor) the
// body is neither rising nor sinking.
static int sp_grounded(double id, void *) {
    if (ride_standing((dai_node)(uint32_t)id)) return 1;
    double v[3] = { 0, 0, 0 };
    if (!sp_get_vel(id, v, nullptr)) return 0;
    return (v[1] > -0.35 && v[1] < 0.35) ? 1 : 0;
}

// The right stick looks around like the mouse: a full tilt is this far per tick.
const double PAD_LOOK_PIXELS = 12.0;

static void sp_mouse(double *dx, double *dy, int *buttons, void *) {
    if (cutscene_holds_input()) {
        if (dx) *dx = 0;
        if (dy) *dy = 0;
        if (buttons) *buttons = 0;
        return;
    }
    if (dx) *dx = state().input.mouse_dx + state().input.pad.axes[PAD_RX] * PAD_LOOK_PIXELS;
    if (dy) *dy = state().input.mouse_dy + state().input.pad.axes[PAD_RY] * PAD_LOOK_PIXELS;
    if (buttons) *buttons = state().input.mouse_buttons;
}

static dai_script_play_host g_play_host = {
    sp_key, sp_get_vel, sp_set_vel, sp_impulse, sp_grounded, sp_mouse, nullptr, sp_drive, sp_vehicle_state,
    sp_wheel_state, sp_get_spin, sp_set_spin
};

}  // namespace

bool script_key_down(const char *name) { return held(name) || held(pad_alias(name)); }

const dai_script_play_host *play_host() { return &g_play_host; }

}  // namespace daigame
