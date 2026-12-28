// Everything that reaches a running game, scripted or from the window: applied
// and recorded in one place, so the recording cannot miss an input.
#include "game_state.hpp"
#include "key_names.hpp"
#include "game_ui.hpp"

#include <algorithm>
#include <vector>

namespace daigame {
namespace {

const char *const WINDOW_KEYS[] = { "space", "enter", "escape", "tab", "left", "right", "up",
                                    "down", "shift", "ctrl", "alt" };

bool key_held(const char *name) {
    uint32_t codes[2];
    return key_codes(name, codes) && state().input.held.count(codes[0]);
}

void apply_key(const char *name, bool down) {
    uint32_t codes[2];
    const int n = key_codes(name, codes);
    if (!n) return;
    // Scripted shift/ctrl/alt press the left key only.
    if (down) state().input.held.insert(codes[0]);
    else for (int i = 0; i < n; ++i) state().input.held.erase(codes[i]);
}

void apply_mouse(double dx, double dy, int buttons) {
    Input &in = state().input;
    in.mouse_dx = dx;
    in.mouse_dy = dy;
    in.mouse_buttons = buttons;
}

void apply_pad(bool connected, const float *axes) {
    PadState &pad = state().input.pad;
    pad.connected = connected;
    std::copy(axes, axes + PAD_AXIS_COUNT, pad.axes);
}

InputEvent event_now(InputEvent::Kind kind) {
    InputEvent event;
    event.tick = run_tick();
    event.kind = kind;
    return event;
}

bool sample_key(const char *name) {
    uint32_t codes[2];
    const int n = key_codes(name, codes);
    for (int i = 0; i < n; ++i)
        if (dai_window_key_down(state().input.window, codes[i])) return true;
    return false;
}

std::vector<std::string> window_key_names() {
    std::vector<std::string> names(std::begin(WINDOW_KEYS), std::end(WINDOW_KEYS));
    for (char c = 'a'; c <= 'z'; ++c) names.push_back(std::string(1, c));
    for (char c = '0'; c <= '9'; ++c) names.push_back(std::string(1, c));
    return names;
}

void sample_keys() {
    std::set<std::string> &held_back = state().input.held_back;
    for (const std::string &name : window_key_names()) {
        const bool down = sample_key(name.c_str());
        if (!down) held_back.erase(name);
        if (held_back.count(name)) continue;
        if (down != key_held(name.c_str())) set_key(name.c_str(), down);
    }
}

void sample_mouse() {
    Input &in = state().input;
    int x = 0, y = 0, dx = 0, dy = 0;
    uint32_t buttons = 0;
    if (!dai_window_mouse(in.window, &x, &y, &buttons)) return;
    if (dai_window_mouse_captured(in.window)) {
        // Mouse look: the backend already measured the movement and the pointer
        // never leaves the middle, so subtracting positions would give zero.
        dai_window_mouse_delta(in.window, &dx, &dy);
        in.mouse_have = 0;            // the absolute history means nothing now
    } else {
        if (in.mouse_have) { dx = x - in.mouse_last_x; dy = y - in.mouse_last_y; }
        in.mouse_last_x = x;
        in.mouse_last_y = y;
        in.mouse_have = 1;
    }
    if (dx != in.mouse_dx || dy != in.mouse_dy || (int)buttons != in.mouse_buttons)
        set_mouse(dx, dy, (int)buttons);
}

}  // namespace

void attach_window(dai_window *window) { state().input.window = window; }

bool set_key(const char *name, bool down) {
    uint32_t codes[2];
    if (!key_codes(name, codes)) return false;
    InputEvent event = event_now(InputEvent::KEY);
    event.text = name;
    event.down = down;
    state().timeline.record(event);
    apply_key(name, down);
    return true;
}

void set_mouse(double dx, double dy, int buttons) {
    InputEvent event = event_now(InputEvent::MOUSE);
    event.dx = dx;
    event.dy = dy;
    event.buttons = buttons;
    state().timeline.record(event);
    apply_mouse(dx, dy, buttons);
}

void set_pad(const PadState &pad) {
    for (int i = 0; i < PAD_BUTTON_COUNT; ++i) {
        const bool down = (pad.buttons >> i) & 1u;
        const char *name = PAD_BUTTON_NAMES[i];
        std::set<std::string> &held_back = state().input.held_back;
        if (!down) held_back.erase(name);
        if (!held_back.count(name) && down != key_held(name)) set_key(name, down);
    }
    const PadState &now = state().input.pad;
    if (pad.connected == now.connected && std::equal(pad.axes, pad.axes + PAD_AXIS_COUNT, now.axes)) return;
    InputEvent event = event_now(InputEvent::PAD);
    event.connected = pad.connected;
    std::copy(pad.axes, pad.axes + PAD_AXIS_COUNT, event.axes);
    state().timeline.record(event);
    apply_pad(pad.connected, pad.axes);
}

bool input_code(const std::string &code, std::string *json, std::string *error) {
    InputEvent event = event_now(InputEvent::EVAL);
    event.text = code;
    if (!eval(code, json, error)) return false;
    state().timeline.record(event);
    return true;
}

void hold_back_window_keys() {
    if (!state().input.window) return;
    for (const std::string &name : window_key_names())
        if (sample_key(name.c_str())) state().input.held_back.insert(name);
    for (const char *name : PAD_BUTTON_NAMES)
        if (key_held(name)) state().input.held_back.insert(name);
}

void sample_window() {
    if (!state().input.window) return;
    sample_keys();
    sample_mouse();
    PadState raw;
    poll_gamepad(&raw);
    set_pad(shape_pad(raw));
}

void apply_due_inputs() {
    State &g = state();
    while (const InputEvent *event = g.timeline.take_due(run_tick())) {
        if (event->kind == InputEvent::KEY) apply_key(event->text.c_str(), event->down);
        if (event->kind == InputEvent::MOUSE) apply_mouse(event->dx, event->dy, event->buttons);
        if (event->kind == InputEvent::PAD) apply_pad(event->connected, event->axes);
        if (event->kind == InputEvent::UI) apply_ui_event(event->text);
        if (event->kind != InputEvent::EVAL) continue;
        std::string json, error;
        eval(event->text, &json, &error);
    }
}

size_t pending_inputs() { return state().timeline.pending(); }

}  // namespace daigame
