// Render effects (include/dai_effects.h) of a running game. Three places may
// ask for them and the later one wins, field by field: the main camera's
// "camera.effects", fx.set() in a behaviour, and the host's override.
#include "game_state.hpp"

namespace daigame {
namespace {

struct Wanted {
    dai_effects effects{};
    int quality = DAI_QUALITY_MEDIUM;

    bool add(const std::string &text, std::string *error) {
        char message[256] = { 0 };
        if (dai_effects_parse(text.c_str(), &effects, &quality, message, sizeof(message))) return true;
        if (error) *error = message;
        return false;
    }
};

std::string scene_effects() {
    const State &g = state();
    dai_node_desc camera{};
    if (g.camera == DAI_INVALID_NODE || dai_doc_get(g.doc, g.camera, &camera) != DAI_OK) return "";
    return camera.camera_effects;
}

std::string script_effects() {
    // "look" goes first: what is named beside it wins. "enabled" goes last: naming any
    // other field switches the effects on
    std::string look, text, enabled;
    for (const auto &entry : state().effects.script) {
        std::string &part = entry.first == "look" ? look : entry.first == "enabled" ? enabled : text;
        part += entry.first + "=" + entry.second + " ";
    }
    return look + text + enabled;
}

}  // namespace

int set_script_effect(const char *key, const char *value, void *) {
    const std::string pair = std::string(key) + "=" + value;
    // one pair only: a value must not smuggle in a second one
    if (pair.find_first_of(" ,\t\r\n") != std::string::npos || !Wanted().add(pair, nullptr)) return 0;
    state().effects.script[key] = value;
    return 1;
}

void clear_script_effects() { state().effects.script.clear(); }

bool override_effects(const std::string &text, std::string *error) {
    if (!Wanted().add(text, error)) return false;
    state().effects.host = text;
    return true;
}

std::string wanted_effects() {
    const State &g = state();
    return scene_effects() + " " + script_effects() + g.effects.sequence + " " + g.effects.host;
}

void apply_effects() {
    State &g = state();
    game_camera();      // finds the camera node when it is not known yet
    const std::string text = wanted_effects();
    if (text == g.effects.applied) return;
    g.effects.applied = text;
    Wanted wanted;
    std::string error;
    if (!wanted.add(text, &error)) { log("%s", error.c_str()); return; }
    dai_render_quality(g.renderer, wanted.quality);
    dai_render_effects(g.renderer, &wanted.effects);
    g.effects.resolved = wanted.effects;
}

}  // namespace daigame
