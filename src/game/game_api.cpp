// What `game.*` in a behaviour does. One row per call in the table below.
#include "game_state.hpp"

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

typedef double (*Call)(const char *text, const double *values);

double request_save(const char *slot, const double *) {
    if (slot_ok(slot)) state().run.save_request = slot;
    return 0;
}

double request_load(const char *slot, const double *) {
    if (slot_ok(slot)) state().run.load_request = slot;
    return 0;
}

double request_restart(const char *, const double *) {
    state().run.restart_request = true;
    return 0;
}

double has_save(const char *slot, const double *) {
    std::string text;
    return slot_ok(slot) && read_file(slot_file(slot), &text) ? 1 : 0;
}

void finish(Outcome outcome, const char *kind, const char *reason) {
    State &g = state();
    if (g.run.goal.outcome != Outcome::RUNNING) return;
    g.run.goal.outcome = outcome;
    g.run.goal.reason = reason;
    g.events.push_back(Event{ dai_current_tick(g.world), kind, reason, "", 0 });
}

double report_win(const char *reason, const double *) {
    finish(Outcome::WON, "win", reason);
    return 0;
}

double report_lose(const char *reason, const double *) {
    finish(Outcome::LOST, "lose", reason);
    return 0;
}

double report_progress(const char *, const double *v) {
    state().run.goal.progress = v[0] < 0 ? 0 : v[0] > 1 ? 1 : v[0];
    return 0;
}

double set_player(const char *controls, const double *v) {
    state().run.goal.player = (dai_node)(uint32_t)v[0];
    state().run.goal.controls = controls;
    return 0;
}

double set_objective(const char *, const double *v) {
    state().run.goal.objective = (dai_node)(uint32_t)v[0];
    return 0;
}

double freeze(const char *, const double *v) { game_freeze((int)v[0]); return 0; }
double shake(const char *, const double *v) { game_shake(v[0], (int)v[1]); return 0; }
double burst(const char *preset, const double *v) {
    game_burst(preset, dai_vec3{ (float)v[0], (float)v[1], (float)v[2] });
    return 0;
}
double current_tick_value(const char *, const double *) { return (double)dai_current_tick(state().world); }
double is_over(const char *, const double *) { return state().run.goal.outcome != Outcome::RUNNING ? 1 : 0; }

struct Entry { const char *name; Call call; };

const Entry CALLS[] = {
    { "save", request_save },         { "load", request_load },
    { "has", has_save },              { "restart", request_restart },
    { "win", report_win },            { "lose", report_lose },
    { "progress", report_progress },  { "player", set_player },
    { "objective", set_objective },   { "freeze", freeze },
    { "shake", shake },               { "burst", burst },
    { "tick", current_tick_value },   { "over", is_over },
};

double game_call(const char *name, const char *text, const double *values, int, void *) {
    for (const Entry &entry : CALLS)
        if (std::strcmp(entry.name, name) == 0) return entry.call(text, values);
    return 0;
}

const dai_script_game_host g_game_host = { game_call, nullptr };

}  // namespace

const dai_script_game_host *game_host() { return &g_game_host; }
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
    if (g.run.replaying) return;
    if (!save.empty()) write_slot(save);
    if (!load.empty()) load_slot(load);
    else if (again) restart_fresh();
}

}  // namespace daigame
