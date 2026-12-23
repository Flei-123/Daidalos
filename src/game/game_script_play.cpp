// input.* and body.* for behaviours. Keys come from the window, from the
// scripted input of the agent tool, or both.
#include "game_state.hpp"

#include <cstring>
#include "key_names.hpp"

namespace daigame {
namespace {

static dai_body body_of(double id) {
    dai_entity ent = state().sync ? dai_doc_sync_entity(state().sync, (dai_node)(uint32_t)id) : 0;
    return (ent && state().scene) ? dai_scene_body(state().scene, ent) : 0;
}

static int sp_key(const char *name, void *) {
    uint32_t codes[2];
    int n = key_codes(name, codes);
    const Input &in = state().input;
    for (int i = 0; i < n; ++i) {
        if (in.held.count(codes[i])) return 1;
        if (in.window && dai_window_key_down(in.window, codes[i])) return 1;
    }
    return 0;
}

static int sp_get_vel(double id, double *xyz, void *) {
    if (!xyz) return 0;
    xyz[0] = xyz[1] = xyz[2] = 0.0;
    dai_body b = body_of(id);
    if (!b) return 0;
    dai_vec3 l{}, a{};
    if (dai_body_get_velocity(state().world, b, &l, &a) != DAI_OK) return 0;
    xyz[0] = l.x; xyz[1] = l.y; xyz[2] = l.z;
    return 1;
}

static void sp_set_vel(double id, const double *xyz, void *) {
    dai_body b = body_of(id);
    if (!b || !xyz) return;
    dai_vec3 l{}, a{};
    dai_body_get_velocity(state().world, b, &l, &a);        // keep the spin
    dai_body_set_velocity(state().world, b,
                          dai_vec3{ (float)xyz[0], (float)xyz[1], (float)xyz[2] }, a);
}

static void sp_impulse(double id, const double *xyz, void *) {
    dai_body b = body_of(id);
    if (!b || !xyz) return;
    dai_body_add_impulse(state().world, b,
                         dai_vec3{ (float)xyz[0], (float)xyz[1], (float)xyz[2] });
}

// "Is there floor under me" - the same measurement the editor makes: a body
// that is neither rising nor sinking is standing on something.
static int sp_grounded(double id, void *) {
    double v[3] = { 0, 0, 0 };
    if (!sp_get_vel(id, v, nullptr)) return 0;
    return (v[1] > -0.35 && v[1] < 0.35) ? 1 : 0;
}

static void sp_mouse(double *dx, double *dy, int *buttons, void *) {
    if (dx) *dx = state().input.mouse_dx;
    if (dy) *dy = state().input.mouse_dy;
    if (buttons) *buttons = state().input.mouse_buttons;
}

static dai_script_play_host g_play_host = {
    sp_key, sp_get_vel, sp_set_vel, sp_impulse, sp_grounded, sp_mouse, nullptr
};

}  // namespace

void poll_mouse() {
    Input &in = state().input;
    if (!in.window) return;           // scripted mouse values are set by the host
    in.mouse_dx = in.mouse_dy = 0;
    int x = 0, y = 0;
    uint32_t b = 0;
    if (!dai_window_mouse(in.window, &x, &y, &b)) return;
    if (dai_window_mouse_captured(in.window)) {
        // Mouse look: the backend already measured the movement and the pointer
        // never leaves the middle, so subtracting positions would give zero.
        int mdx = 0, mdy = 0;
        dai_window_mouse_delta(in.window, &mdx, &mdy);
        in.mouse_dx = mdx;
        in.mouse_dy = mdy;
        in.mouse_have = 0;            // the absolute history means nothing now
    } else {
        if (in.mouse_have) { in.mouse_dx = x - in.mouse_last_x; in.mouse_dy = y - in.mouse_last_y; }
        in.mouse_last_x = x; in.mouse_last_y = y; in.mouse_have = 1;
    }
    in.mouse_buttons = (int)b;
}

const dai_script_play_host *play_host() { return &g_play_host; }

}  // namespace daigame
