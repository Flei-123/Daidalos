// The shell around the playing: standing still while a menu is open, leaving, going on with an
// earlier run, and what a player chooses once and keeps. `kit.gameMenu` is made of these calls;
// docs/GAME_API.md, "Title, pause and settings".
#include "game_state.hpp"
#include "game_ui.hpp"
#include "script_calls.hpp"

#include "dai_audio.h"
#include "dai_json.hpp"
#include "dai_json_write.hpp"

namespace daigame {
namespace {

const struct { const char *name; int bus; } BUSES[] = {
    { "all", DAI_AUDIO_BUS_MASTER }, { "music", DAI_AUDIO_BUS_MUSIC }, { "effects", DAI_AUDIO_BUS_SFX },
};

// Answers whether the game stands still now. A pause takes no ticks, so a replay passes it by, and
// the playtest bot, who counts ticks, is never held up by one.
double pause(const CallArgs &a) {
    State &g = state();
    if (g.run.replaying || !g.options.pausable) return 0;
    g.run.paused = a.at(0) != 0;
    return g.run.paused ? 1 : 0;
}

double set_in_menu(const CallArgs &a) { state().run.in_menu = a.at(0) != 0; return 0; }
double is_paused(const CallArgs &) { return state().run.paused ? 1 : 0; }
// Once per question: the window lost the player since the last one.
double pause_asked(const CallArgs &) {
    const bool asked = state().run.pause_asked;
    state().run.pause_asked = false;
    return asked ? 1 : 0;
}

double quit(const CallArgs &) { state().quit_asked = true; return 0; }

double volume(const CallArgs &a) {
    for (const auto &entry : BUSES) {
        if (!state().audio || entry.name != std::string(a.text)) continue;
        const float share = entry.bus == DAI_AUDIO_BUS_MUSIC ? music_share() : 1.0f;
        dai_audio_bus_set(state().audio, entry.bus, (float)a.at(0) * share);
    }
    return 0;
}

double language(const CallArgs &a) { load_strings(a.text); return 0; }

double fullscreen(const CallArgs &a) {
    if (state().input.window) dai_window_fullscreen(state().input.window, a.at(0) != 0);
    return 0;
}

// The run so far as one store value: everything behaviours share under "run-" keys.
double keep(const CallArgs &a) {
    daijson::Json run = daijson::Json::object();
    for (const auto &entry : memory_across_scenes(state().run.memory)) run.set(entry.first, entry.second);
    return store_put(a.text, run.dump()) ? 1 : 0;
}

// False for a run this game cannot go on with: none, or one in a scene it does not have (any more).
bool read_kept(const std::string &slot, std::map<std::string, std::string> *memory) {
    const std::string text = store_take(slot);
    daijson::Document doc;
    std::string error;
    if (text.empty() || !doc.parse(text.data(), text.size(), &error) || !doc.root()) return false;
    for (const daijson::Member &m : doc.root()->members) (*memory)[m.key] = m.value->string();
    return has_scene_of(*memory);
}

double kept(const CallArgs &a) {
    std::map<std::string, std::string> memory;
    return read_kept(a.text, &memory) ? 1 : 0;
}

double recall(const CallArgs &a) {
    std::map<std::string, std::string> memory;
    if (!read_kept(a.text, &memory)) return 0;
    state().run.memory = std::move(memory);
    return 1;
}

// Which scene is loaded is not something the run collected: it stays.
double forget(const CallArgs &) {
    state().run.memory.clear();
    enter_scene(state().scene_path);
    return 1;
}

double text_size(const CallArgs &a) {
    game_ui().context->settings().text_scale = (float)std::max(0.5, std::min(2.0, a.at(0)));
    return 0;
}
double reduced_motion(const CallArgs &a) { game_ui().context->settings().reduced_motion = a.at(0) != 0; return 0; }

const NumberCall CALLS[] = {
    { "pause", pause },   { "paused", is_paused }, { "inMenu", set_in_menu }, { "pauseAsked", pause_asked },
    { "quit", quit },     { "volume", volume },    { "language", language },
    { "fullscreen", fullscreen }, { "textSize", text_size }, { "reducedMotion", reduced_motion },
    { "keep", keep },     { "kept", kept },        { "recall", recall },
    { "forget", forget },
};

}  // namespace

CallTable shell_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}

bool quit_asked() { return state().quit_asked; }
void ask_to_pause() { if (has_menu()) state().run.pause_asked = true; }

bool paused() { return state().run.paused; }
bool in_menu() { return state().run.paused || state().run.in_menu; }

bool has_menu() {
    for (const RunningScript &r : state().scripts)
        if (dai_script_defines(r.script, "paused")) return true;
    return false;
}

}  // namespace daigame
