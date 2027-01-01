// What `game.*` in a behaviour does. One row per call in the table below.
#include "game_state.hpp"
#include "script_calls.hpp"

#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace daigame {
namespace {

const size_t MAX_SLOT_LENGTH = 32;
const char SLOT_SUFFIX[] = ".state.json";

bool slot_ok(const std::string &slot) {
    if (slot.empty() || slot.size() > MAX_SLOT_LENGTH) return false;
    for (char c : slot)
        if (!(c == '_' || c == '-' || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9'))) return false;
    return true;
}

std::string slot_file(const std::string &slot) { return state().save_dir + "/" + slot + SLOT_SUFFIX; }

bool read_file(const std::string &path, std::string *out) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    out->clear();
    char chunk[4096];
    for (size_t n; (n = std::fread(chunk, 1, sizeof(chunk), f)) > 0;) out->append(chunk, n);
    std::fclose(f);
    return true;
}

void write_slot(const std::string &slot) {
    const std::string dir = state().save_dir, path = slot_file(slot), temporary = path + ".tmp";
#ifdef _WIN32
    mkdir(dir.c_str());
#else
    mkdir(dir.c_str(), 0755);
#endif
    const std::string text = save_state();
    FILE *f = std::fopen(temporary.c_str(), "wb");
    bool written = f && std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f) written = std::fclose(f) == 0 && written;
    std::remove(path.c_str());      // Windows does not rename over a file
    if (!written || std::rename(temporary.c_str(), path.c_str()) != 0)
        log("save '%s': cannot write %s", slot.c_str(), path.c_str());
}

void load_slot(const std::string &slot) {
    std::string text, error;
    if (!read_file(slot_file(slot), &text)) { log("load '%s': no such save", slot.c_str()); return; }
    hold_back_window_keys();
    LoadReport report;
    if (!load_state(text, &report, &error)) { log("load '%s': %s", slot.c_str(), error.c_str()); return; }
    if (!report.matches())
        log("load '%s': the game has changed since it was saved", slot.c_str());
}

double request_save(const CallArgs &a) {
    if (slot_ok(a.text)) state().run.save_request = a.text;
    return 0;
}

double request_load(const CallArgs &a) {
    if (slot_ok(a.text)) state().run.load_request = a.text;
    return 0;
}

double request_scene(const CallArgs &a) {
    state().run.scene_request = a.text;
    return 0;
}

double request_restart(const CallArgs &) {
    state().run.restart_request = true;
    return 0;
}

double has_save(const CallArgs &a) {
    std::string text;
    return slot_ok(a.text) && read_file(slot_file(a.text), &text) ? 1 : 0;
}

void finish(Outcome outcome, const char *kind, const char *reason) {
    State &g = state();
    if (g.run.goal.outcome != Outcome::RUNNING) return;
    g.run.goal.outcome = outcome;
    g.run.goal.reason = reason;
    g.events.push_back(Event{ run_tick(), kind, reason, "", 0 });
}

double report_win(const CallArgs &a) {
    finish(Outcome::WON, "win", a.text);
    return 0;
}

double report_lose(const CallArgs &a) {
    finish(Outcome::LOST, "lose", a.text);
    return 0;
}

double report_progress(const CallArgs &a) {
    state().run.goal.progress = a.at(0) < 0 ? 0 : a.at(0) > 1 ? 1 : a.at(0);
    return 0;
}

double set_player(const CallArgs &a) {
    state().run.goal.player = (dai_node)(uint32_t)a.at(0);
    state().run.goal.controls = a.text;
    state().run.goal.facing = a.at(1);
    state().run.goal.pitch = a.at(2);
    state().run.goal.turn = a.at(3);
    state().run.goal.eyes = (dai_node)(uint32_t)a.at(4);
    return 0;
}

double set_objective(const CallArgs &a) {
    state().run.goal.objective = (dai_node)(uint32_t)a.at(0);
    state().run.goal.words = a.text;
    return 0;
}

double freeze(const CallArgs &a) { game_freeze((int)a.at(0)); return 0; }
double shake(const CallArgs &a) { game_shake(a.at(0), (int)a.at(1)); return 0; }
double burst(const CallArgs &a) {
    game_burst(a.text, dai_vec3{ (float)a.at(0), (float)a.at(1), (float)a.at(2) });
    return 0;
}
double current_tick_value(const CallArgs &) { return (double)run_tick(); }
double is_over(const CallArgs &) { return state().run.goal.outcome != Outcome::RUNNING ? 1 : 0; }

const NumberCall CALLS[] = {
    { "save", request_save },         { "load", request_load },
    { "has", has_save },              { "restart", request_restart },
    { "scene", request_scene },
    { "win", report_win },            { "lose", report_lose },
    { "progress", report_progress },  { "player", set_player },
    { "objective", set_objective },   { "freeze", freeze },
    { "shake", shake },               { "burst", burst },
    { "tick", current_tick_value },   { "over", is_over },
};

// Domains register here; see script_calls.hpp.
CallTable (*const TABLES[])() = { session_calls, shell_calls, query_calls, nav_calls, pad_calls, pose_calls, way_calls, figure_calls,
                                  tentacle_calls,
                              power_calls, eyes_calls, cutscene_calls,
                              sea_calls, flood_calls, decal_calls, part_calls, net_calls,
                              destruction_calls, wildfire_calls };

template <typename Entry>
const Entry *find_call(const Entry *entries, size_t count, const char *name) {
    for (size_t i = 0; i < count; ++i)
        if (std::strcmp(entries[i].name, name) == 0) return &entries[i];
    return nullptr;
}

double game_call(const char *name, const char *text, const double *values, int count, void *) {
    for (auto table : TABLES) {
        const CallTable t = table();
        if (const NumberCall *call = find_call(t.numbers, t.number_count, name))
            return call->run(CallArgs{ text, values, count });
    }
    return 0;
}

const double *game_list(const char *name, const char *text, const double *values, int count,
                        int *size, void *) {
    static std::vector<double> answer;      // valid until the next call
    answer.clear();
    for (auto table : TABLES) {
        const CallTable t = table();
        if (const ListCall *call = find_call(t.lists, t.list_count, name))
            call->run(CallArgs{ text, values, count }, &answer);
    }
    *size = (int)answer.size();
    return answer.data();
}

const dai_script_game_host g_game_host = { game_call, nullptr, game_list };

}  // namespace

const dai_script_game_host *game_host() { return &g_game_host; }

CallTable session_calls() {
    CallTable table;
    table.numbers = CALLS;
    table.number_count = sizeof(CALLS) / sizeof(CALLS[0]);
    return table;
}
const Goal &goal() { return state().run.goal; }

// Saving and loading happen between two ticks, never under a running script.
// A replay passes these calls by: the files were written the first time round.
void handle_requests() {
    State &g = state();
    const std::string save = g.run.save_request, load = g.run.load_request;
    const bool again = g.run.restart_request;
    g.run.save_request.clear();
    g.run.load_request.clear();
    g.run.restart_request = false;
    // First, so a save made on the same tick holds the scene a replay arrives in.
    // A replay has to make the change too.
    const std::string scene = g.run.scene_request;
    g.run.scene_request.clear();
    if (!scene.empty() && !again && load.empty()) change_scene(scene);
    if (g.run.replaying) return;
    if (!save.empty()) write_slot(save);
    if (!load.empty()) load_slot(load);
    else if (again) restart_fresh();
}

}  // namespace daigame
