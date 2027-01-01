// Behaviours: one QuickJS context per script entry of a node.
#include <algorithm>
#include "game_state.hpp"
#include "game_ui.hpp"
#include "script_params.hpp"

#include "dai_prelude.h"

#include <chrono>
#include <cstdlib>
#include <cstring>

namespace daigame {
namespace {

char *include_read(const char *path, size_t *len, void *) {
    const std::string vpath = std::string("assets/") + path;
    size_t n = 0;
    void *bytes = dai_vfs_read(vpath.c_str(), &n);
    if (!bytes) return nullptr;
    char *out = (char *)std::malloc(n + 1);
    if (out) { std::memcpy(out, bytes, n); out[n] = 0; *len = n; }
    dai_vfs_free(bytes);
    return out;
}

void include_release(char *data, void *) { std::free(data); }

const dai_script_include_host g_include_host = { include_read, include_release, nullptr };

void bind_hosts(dai_script *s) {
    dai_script_bind_nodes(s, node_host());
    dai_script_bind_play(s, play_host());
    dai_script_bind_ui(s, ui_script_host());
    dai_script_bind_audio(s, audio_host());
    dai_script_bind_voice(s, voice_host());
    dai_script_bind_fx(s, fx_host());
    dai_script_bind_game(s, game_host());
    dai_script_bind_include(s, &g_include_host);
    bind_store(s);
}

// Math.random and Date.now are the two ways a behaviour can differ between two
// runs of the same inputs. xorshift32, seeded per script instance.
void make_deterministic(dai_script *s, uint32_t seed) {
    char js[512];
    std::snprintf(js, sizeof(js),
        "Math.random = (function () { var s = %u; return function () {"
        " s ^= s << 13; s >>>= 0; s ^= s >>> 17; s ^= s << 5; s >>>= 0;"
        " return s / 4294967296; }; })();"
        // dai_script_set_number() writes into the `state` object.
        "Date.now = function () { return state.__time_ms || 0; };",
        seed ? seed : 1u);
    char err[256] = { 0 };
    if (dai_script_eval(s, js, "determinism", err, sizeof(err)) != DAI_OK)
        log("determinism prelude: %s", err);
}

// "a.js{target=Box};b.js" -> one entry per behaviour.
std::vector<std::string> split_entries(const char *field) {
    std::vector<std::string> entries;
    std::string current;
    for (const char *c = field; ; ++c) {
        if (*c != ';' && *c) { current += *c; continue; }
        if (!current.empty()) entries.push_back(current);
        current.clear();
        if (!*c) return entries;
    }
}

// `self` as one of the object model's Nodes, then init().
void initialise(dai_script *s, dai_node node, const std::string &path) {
    char err[512] = { 0 };
    if (dai_script_prelude(s, err, sizeof(err)) != DAI_OK && err[0])
        log("prelude: %s", err);
    char selfjs[96];
    std::snprintf(selfjs, sizeof(selfjs), "var self = __wrapSelf(%u);", (unsigned)(uint32_t)node);
    err[0] = 0;
    dai_script_eval(s, selfjs, "self", err, sizeof(err));
    err[0] = 0;
    const dai_result called = dai_script_call(s, "init", err, sizeof(err));
    if (called != DAI_ERR_NOT_FOUND && err[0]) record_script_error(path, "init", err);
}

// Each of them is optional, but a script without any is never heard of again.
bool has_a_hook(dai_script *s) {
    for (const char *hook : { "init", "frame", "moveFloors", "paused" })
        if (dai_script_defines(s, hook)) return true;
    return false;
}

void start_one(dai_node node, const std::string &entry) {
    std::string path = entry, inner;
    const size_t open = entry.find('{');
    if (open != std::string::npos) {
        path = entry.substr(0, open);
        const size_t close = entry.find('}', open);
        inner = entry.substr(open + 1, close == std::string::npos ? close : close - open - 1);
    }
    // The field holds the path relative to assets/, as the editor writes it.
    const std::string vpath = "assets/" + path;
    size_t len = 0;
    void *code = dai_vfs_read(vpath.c_str(), &len);
    if (!code) {
        record_script_error(path, "load", dai_vfs_last_error());
        return;
    }
    const std::string source((const char *)code, len);
    dai_vfs_free(code);
    char err[512] = { 0 };
    dai_script *s = dai_script_create(err, sizeof(err));
    if (!s) { record_script_error(path, "load", err); return; }
    bind_hosts(s);
    dai_script_set_number(s, "self", (double)(uint32_t)node);
    State &g = state();
    make_deterministic(s, g.options.seed + (uint32_t)g.scripts.size() * 2654435761u);
    const std::string params = script_params_js(source.data(), source.size(), inner);
    if (!params.empty() && dai_script_eval(s, params.c_str(), "params", err, sizeof(err)) != DAI_OK)
        record_script_error(path, "params", err);
    if (dai_script_eval(s, source.c_str(), path.c_str(), err, sizeof(err)) != DAI_OK) {
        record_script_error(path, "load", err);
        dai_script_destroy(s);
        return;
    }
    const std::string fields = script_fields_js(source.data(), source.size(), inner);
    if (!fields.empty() && dai_script_eval(s, fields.c_str(), "fields", err, sizeof(err)) != DAI_OK)
        record_script_error(path, "params", err);
    if (!has_a_hook(s))
        record_script_error(path, "load", "it has no init(), frame(), moveFloors() or paused(): nothing in it ever runs");
    initialise(s, node, path);
    g.scripts.push_back(RunningScript{ s, path, node });
}

// The first "(file:line)" or "at file:line" of a QuickJS stack.
void locate(const std::string &message, std::string *file, int *line) {
    *file = std::string();
    *line = 0;
    for (size_t at = message.find("at "); at != std::string::npos; at = message.find("at ", at + 3)) {
        const size_t eol = message.find('\n', at);
        std::string frame = message.substr(at + 3, eol == std::string::npos ? eol : eol - at - 3);
        const size_t paren = frame.rfind('(');
        if (paren != std::string::npos) frame = frame.substr(paren + 1);
        if (!frame.empty() && frame.back() == ')') frame.pop_back();
        size_t colon = frame.rfind(':');
        // Newer QuickJS writes file:line:column.
        if (colon != std::string::npos) {
            const size_t previous = frame.rfind(':', colon - 1);
            if (previous != std::string::npos && std::atoi(frame.c_str() + previous + 1) > 0)
                colon = previous;
        }
        if (colon == std::string::npos) continue;
        const int number = std::atoi(frame.c_str() + colon + 1);
        if (number <= 0) continue;
        *file = frame.substr(0, colon);
        *line = number;
        return;
    }
}

}  // namespace

// The same error every frame is one finding, not thousands.
void record_script_error(const std::string &script, const char *phase,
                         const std::string &message) {
    State &g = state();
    for (const ScriptError &e : g.errors)
        if (e.script == script && e.phase == phase && e.message == message) return;
    ScriptError e{ run_tick(), script, phase, message, std::string(), 0 };
    locate(message, &e.file, &e.line);
    g.errors.push_back(e);
    // "script x.js: ..." / "script x.js init: ..." is what the checks grep for.
    log("%s %s%s: %s", e.phase == "asset" ? "asset" : "script", script.c_str(), e.phase == "init" ? " init" : "",
        message.c_str());
}

void start_scripts() {
    State &g = state();
    for (dai_node node : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->script[0]) continue;
        const dai_node_desc &r = *record;
        for (const std::string &entry : split_entries(r.script)) {
            start_one(node, entry);
            loading_step();
        }
    }
    log("scripts: %u running", (unsigned)g.scripts.size());
}

void start_node_scripts(const std::vector<dai_node> &nodes) {
    State &g = state();
    for (dai_node node : nodes) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->script[0]) continue;
        const dai_node_desc &r = *record;
        for (const std::string &entry : split_entries(r.script)) start_one(node, entry);
    }
}

void stop_node_scripts(const std::set<dai_node> &nodes) {
    State &g = state();
    const auto gone = std::stable_partition(g.scripts.begin(), g.scripts.end(),
                                            [&](const RunningScript &r) { return !nodes.count(r.node); });
    for (auto it = gone; it != g.scripts.end(); ++it) dai_script_destroy(it->script);
    g.scripts.erase(gone, g.scripts.end());
}

std::map<std::string, double> script_costs() {
    std::map<std::string, double> costs;
    for (const RunningScript &r : state().scripts) costs[r.path] += r.spent;
    return costs;
}

void run_scripts(double dt, const char *hook) {
    State &g = state();
    const double time_ms = (double)run_tick() * 1000.0 /
                           (g.boot.tick_hz > 0 ? g.boot.tick_hz : 60);
    for (size_t i = 0; i < g.scripts.size(); ++i) {
        // A destroyed node has no behaviour left, even if it destroyed itself.
        if (!dai_doc_valid(g.doc, g.scripts[i].node)) continue;
        char err[512] = { 0 };
        // state.dt, under the name the editor uses, so behaviours stay frame
        // rate independent.
        const auto start = std::chrono::steady_clock::now();
        dai_script_set_number(g.scripts[i].script, "dt", dt);
        dai_script_set_number(g.scripts[i].script, "__time_ms", time_ms);
        const dai_result called = dai_script_call(g.scripts[i].script, hook, err, sizeof(err));
        if (called != DAI_OK && called != DAI_ERR_NOT_FOUND && err[0])
            record_script_error(g.scripts[i].path, hook, err);
        // a script may have started others: the place in the list may have moved, its number has not
        g.scripts[i].spent += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    }
}

void stop_scripts() {
    State &g = state();
    for (const RunningScript &r : g.scripts) dai_script_destroy(r.script);
    g.scripts.clear();
    if (g.console) dai_script_destroy(g.console);
    g.console = nullptr;
}

bool eval(const std::string &code, std::string *json, std::string *error) {
    State &g = state();
    char err[512] = { 0 };
    if (!g.console) {
        g.console = dai_script_create(err, sizeof(err));
        if (!g.console) { *error = err; return false; }
        bind_hosts(g.console);
        make_deterministic(g.console, g.options.seed);
        dai_script_prelude(g.console, err, sizeof(err));
    }
    dai_script_set_string(g.console, "__code", code.c_str());
    // Indirect eval: `var` at top level stays visible to the next call.
    const char *wrapper =
        "(function () { var v = (0, eval)(state.__code);"
        " state.__json = JSON.stringify(v === undefined ? null : v); })();";
    if (dai_script_eval(g.console, wrapper, "eval", err, sizeof(err)) != DAI_OK) {
        *error = err;
        return false;
    }
    if (dai_doc_sync_apply(g.sync) != 0) g.sync_changed = true;
    const size_t size = dai_script_get_string_size(g.console, "__json");
    std::string out(size + 1, '\0');
    dai_script_get_string(g.console, "__json", &out[0], out.size());
    out.resize(std::strlen(out.c_str()));
    *json = out.empty() ? std::string("null") : out;
    return true;
}

}  // namespace daigame
