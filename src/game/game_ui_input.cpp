// Keys, gamepad and pointer into the UI. What comes out is recorded as an action ({tick, id,
// action}), so a replay needs neither the pointer nor the layout to do the same.
#include "game_ui.hpp"

#include "dai_json.hpp"
#include "dai_json_write.hpp"

#include <algorithm>

namespace daigame {
namespace {

enum Way { UP, DOWN, LEFT, RIGHT, ACCEPT, CANCEL, WAYS };
// Gamepad buttons count through the key names they alias (key_names.cpp).
const char *const WAY_KEYS[WAYS][3] = {
    { "up", "w", nullptr }, { "down", "s", nullptr }, { "left", "a", nullptr }, { "right", "d", nullptr },
    { "enter", "space", "e" }, { "escape", "pad-b", nullptr },
};

// dai_window_mouse counts buttons as X11 does, from 1.
constexpr int LEFT_BUTTON = 1 << 1;

uint32_t ways_held() {
    const dai_script_play_host *play = play_host();
    uint32_t held = 0;
    for (int way = 0; way < WAYS; ++way)
        for (const char *name : WAY_KEYS[way])
            if (name && play->key(name, play->user)) held |= 1u << way;
    return held;
}

// A player's window has a free pointer or a captured one that only moves; a test has only movements.
void move_pointer(GameUi &ui) {
    const Input &in = state().input;
    const float width = state().view_width > 0 ? state().view_width : 1920;
    const float height = state().view_height > 0 ? state().view_height : 1080;
    int x = 0, y = 0;
    uint32_t buttons = 0;
    if (in.window && !dai_window_mouse_captured(in.window) && dai_window_mouse(in.window, &x, &y, &buttons)) {
        ui.pointer_used = ui.pointer_used || (float)x != ui.pointer_x || (float)y != ui.pointer_y;
        ui.pointer_x = (float)x;
        ui.pointer_y = (float)y;
        return;
    }
    if (!ui.pointer_used && !in.mouse_dx && !in.mouse_dy && !in.mouse_buttons) return;
    if (!ui.pointer_used) { ui.pointer_x = width * 0.5f; ui.pointer_y = height * 0.5f; }
    ui.pointer_used = true;
    ui.pointer_x = std::max(0.0f, std::min(width - 1, ui.pointer_x + (float)in.mouse_dx));
    ui.pointer_y = std::max(0.0f, std::min(height - 1, ui.pointer_y + (float)in.mouse_dy));
}

std::string event_text(const daiui::Action &a) {
    daijson::Json out = daijson::Json::object();
    out.set("layer", a.layer).set("id", a.id).set("action", a.kind);
    if (a.value.type == daiui::Value::BOOL) out.set("value", a.value.boolean);
    if (a.value.type == daiui::Value::NUMBER) out.set("value", a.value.number);
    if (a.value.type == daiui::Value::STRING) out.set("value", a.value.text);
    return out.dump();
}

}  // namespace

// A pause takes no ticks, so there is nothing to record it against: a replay passes it by.
void deliver_ui_action(const daiui::Action &action) {
    if (!state().run.paused) {
        InputEvent event;
        event.tick = run_tick();
        event.kind = InputEvent::UI;
        event.text = event_text(action);
        state().timeline.record(event);
    }
    game_ui().inbox.push_back(action);
}

void apply_ui_event(const std::string &json) {
    daijson::Document doc;
    std::string error;
    if (!doc.parse(json.data(), json.size(), &error) || !doc.root()) return;
    const daijson::Value *root = doc.root();
    daiui::Action action{ root->str_at("layer"), root->str_at("id"), root->str_at("action"), {} };
    if (const daijson::Value *v = root->get("value")) {
        if (v->type == daijson::Value::BOOL) action.value = daiui::Value(v->boolean);
        if (v->type == daijson::Value::NUMBER) action.value = daiui::Value(v->number);
        if (v->type == daijson::Value::STRING) action.value = daiui::Value(v->string());
    }
    game_ui().inbox.push_back(action);
}

void ui_before_scripts() {
    GameUi &ui = game_ui();
    const uint32_t held = ways_held(), pressed = held & ~ui.keys_held;
    ui.keys_held = held;
    // recorded actions play themselves; deriving them again from the recorded keys would double them
    if (state().run.replaying || pending_inputs()) return;
    move_pointer(ui);
    daiui::Input in;
    in.has_pointer = ui.pointer_used;
    in.x = ui.pointer_x;
    in.y = ui.pointer_y;
    in.down = (state().input.mouse_buttons & LEFT_BUTTON) != 0;
    in.up = pressed & (1u << UP);
    in.down_key = pressed & (1u << DOWN);
    in.left = pressed & (1u << LEFT);
    in.right = pressed & (1u << RIGHT);
    in.accept = pressed & (1u << ACCEPT);
    in.cancel = pressed & (1u << CANCEL);
    for (const daiui::Action &action : ui.context->input("", in)) deliver_ui_action(action);
}

}  // namespace daigame
