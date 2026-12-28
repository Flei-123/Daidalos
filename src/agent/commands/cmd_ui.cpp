// ui.* - read and operate the game's UI without looking at it (docs/UI.md). Pictures of it at any
// size come from render.shot.
#include "../session.hpp"
#include "../sim_input.hpp"

namespace daiagent {
namespace {

Json element(const daiui::Element &e) {
    Json rect = Json::array();
    for (float v : { e.rect.x, e.rect.y, e.rect.w, e.rect.h }) rect.push((int)(v + (v < 0 ? -0.5f : 0.5f)));
    Json out = Json::object();
    out.set("id", e.id).set("role", e.role).set("text", e.text).set("layer", e.layer).set("rect", rect)
       .set("visible", e.visible).set("enabled", e.enabled).set("focused", e.focused).set("clipped", e.clipped);
    if (!e.screen.empty()) out.set("screen", e.screen);
    return out;
}

Json elements() {
    Json list = Json::array();
    for (const daiui::Element &e : daigame::ui_elements()) list.push(element(e));
    Json out = Json::object();
    out.set("elements", list).set("tick", current_tick()).set("errors", new_errors());
    return out;
}

Result ui_dump(const Args &args) {
    const Result ready = ensure_session(args);
    if (!ready.ok) return ready;
    const int width = args.integer("width", 0), height = args.integer("height", 0);
    if (width > 0 && height > 0) daigame::set_picture_size(width, height);
    return Result::success(elements());
}

// One tick, so the behaviours answer what was done.
Result ui_click(const Args &args) {
    const Result ready = ensure_session(args);
    if (!ready.ok) return ready;
    std::string error;
    if (!daigame::ui_click(args.str("id"), &error)) return Result::fail(code::CHECK_FAILED, error);
    daigame::step();
    return Result::success(elements());
}

Result ui_nav(const Args &args) {
    const Result ready = ensure_session(args);
    if (!ready.ok) return ready;
    static const struct { const char *way, *key; } WAYS[] = {
        { "up", "up" }, { "down", "down" }, { "left", "left" }, { "right", "right" },
        { "accept", "enter" }, { "cancel", "escape" },
    };
    for (const auto &w : WAYS) {
        if (args.str("press") != w.way) continue;
        daigame::set_key(w.key, true);
        daigame::step();
        daigame::set_key(w.key, false);
        daigame::step();
        return Result::success(elements());
    }
    return Result::fail(code::BAD_PARAM, "press: up, down, left, right, accept or cancel");
}

void register_ui_commands() {
    add_command({ "ui.dump", "Every UI element: id, role, text, rect in pixels, visible, enabled, focused, clipped.",
                  join_params(session_params(), {
                      { "width", INTEGER, false, "lay out for a picture this wide (with height)" },
                      { "height", INTEGER, false, "and this high" } }),
                  ui_dump, true });
    add_command({ "ui.click", "Click an element by id; fails when it is hidden, disabled or covered. Steps one tick.",
                  join_params(session_params(), { { "id", STRING, true, "element id from ui.dump" } }),
                  ui_click, true });
    add_command({ "ui.nav", "Press a direction, accept or cancel as keys or a pad would.",
                  join_params(session_params(), { { "press", STRING, true, "up, down, left, right, accept, cancel" } }),
                  ui_nav, true });
}

DAI_COMMAND_MODULE(register_ui_commands)

}  // namespace
}  // namespace daiagent
