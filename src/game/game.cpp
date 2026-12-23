// Session lifecycle: load, run, tear down.
#include "game_state.hpp"
#include "key_names.hpp"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

namespace daigame {
namespace {

LogSink g_sink = nullptr;
void *g_sink_user = nullptr;
State g_state;

const uint32_t MAX_CONTACTS_PER_TICK = 256;

double since_ms(std::chrono::high_resolution_clock::time_point *mark) {
    const auto now = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - *mark).count();
    *mark = now;
    return ms;
}

std::string pick_save_dir(const Options &o) {
    if (!o.save_dir.empty()) return o.save_dir;
    const char *env = std::getenv("DAI_SAVE_DIR");
    if (env && *env) return env;
    if (!o.project_dir.empty()) return o.project_dir + "/saves";
    return "saves";
}

void read_boot_config() {
    State &g = state();
    g.boot = dai_boot_config_default();
    size_t len = 0;
    void *text = dai_vfs_read(DAI_PACK_BOOT_PATH, &len);
    if (text) {
        if (dai_boot_config_parse((const char *)text, len, &g.boot) != DAI_OK)
            log("%s is not a boot config - using the defaults", DAI_PACK_BOOT_PATH);
        dai_vfs_free(text);
    } else {
        // Not an error: running straight out of the editor's project folder.
        log("no %s - starting %s at %dx%d", DAI_PACK_BOOT_PATH, g.boot.scene,
            g.boot.width, g.boot.height);
    }
    if (!g.options.scene.empty())
        std::snprintf(g.boot.scene, sizeof(g.boot.scene), "%s", g.options.scene.c_str());
    log("boot: scene='%s' title='%s' %dx%d msaa=%d tick=%dHz physics=%d",
        g.boot.scene, g.boot.title, g.boot.width, g.boot.height, g.boot.msaa,
        g.boot.tick_hz, g.boot.physics_backend);
    if (g.boot.fullscreen)
        log("note: fullscreen was requested; the window backend has no full screen mode yet");
}

bool create_world(std::string *error) {
    State &g = state();
    dai_config config{};
    config.backend = g.boot.physics_backend;
    config.tick_hz = (uint32_t)g.boot.tick_hz;
    config.max_bodies = (uint32_t)g.boot.max_bodies;
    config.snapshot_ring = 8;          // no timeline scrubbing in a game
    config.seed = g.options.seed;
    if (dai_create(&config, &g.world) != DAI_OK) {
        if (error) *error = "physics world failed to start";
        return false;
    }
    dai_set_gravity(g.world, dai_vec3{ g.boot.gravity[0], g.boot.gravity[1], g.boot.gravity[2] });
    log("physics: %s", dai_backend_name(g.world));
    g.scene = dai_scene_create(g.world);
    g.doc = dai_doc_create();
    g.sync = dai_doc_sync_create(g.doc, g.scene);
    return true;
}

std::string node_name_of_body(dai_body body) {
    State &g = state();
    if (!body) return "world";
    for (dai_node n : all_nodes(g.doc)) {
        const dai_entity e = dai_doc_sync_entity(g.sync, n);
        if (!e || dai_scene_body(g.scene, e) != body) continue;
        dai_node_desc r{};
        if (dai_doc_get(g.doc, n, &r) == DAI_OK) return r.name;
    }
    return "?";
}

// Contacts are only collected for deterministic runs: naming the bodies walks
// the scene, which a shipped game has no use for.
void record_contacts() {
    State &g = state();
    dai_contact contacts[MAX_CONTACTS_PER_TICK];
    const uint32_t n = dai_poll_contacts(g.world, contacts, MAX_CONTACTS_PER_TICK);
    for (uint32_t i = 0; i < n; ++i) {
        // Resting contacts report no impulse and would fill the log every tick.
        if (contacts[i].impulse <= 0.0f) continue;
        g.events.push_back(Event{ dai_current_tick(g.world), "contact",
                                  node_name_of_body(contacts[i].a),
                                  node_name_of_body(contacts[i].b), contacts[i].impulse });
    }
}

void after_physics(double dt) {
    State &g = state();
    auto mark = std::chrono::high_resolution_clock::now();
    if (g.options.deterministic) record_contacts();
    g.gui_cmds.clear();
    run_scripts(dt);
    g.times.scripts += since_ms(&mark);
    if (dai_doc_sync_apply(g.sync) != 0) g.sync_changed = true;
    g.times.sync += since_ms(&mark);
    advance_postfx(dt);
    if (g.audio) dai_audio_update(g.audio);
    g.times.audio += since_ms(&mark);
}

}  // namespace

State &state() { return g_state; }

void set_log_sink(LogSink sink, void *user) {
    g_sink = sink;
    g_sink_user = user;
}

void log(const char *fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (g_sink) g_sink(g_sink_user, line);
}

bool start(const Options &options, std::string *error) {
    stop();
    State &g = state();
    g.options = options;
    g.save_dir = pick_save_dir(options);
    log("save dir: %s", g.save_dir.c_str());
    read_boot_config();
    // Before the world, so a script that plays in init() already has a backend.
    open_audio();
    if (!create_world(error)) return false;
    std::string load_error;
    if (!load_scene(g.doc, g.boot.scene, &load_error)) {
        if (error) *error = "cannot load the startup scene: " + load_error;
        return false;
    }
    log("scene '%s': %u nodes", g.boot.scene, dai_doc_count(g.doc));
    if (options.render && !open_renderer(error)) return false;
    fix_blockout_extents();
    dai_doc_sync_apply(g.sync);
    log("live: %u entities", dai_scene_count(g.scene));
    g.gui_w = (float)(options.width ? options.width : (uint32_t)g.boot.width);
    g.gui_h = (float)(options.height ? options.height : (uint32_t)g.boot.height);
    return true;
}

// There is no play button: after this the behaviours run.
void begin_play() { start_scripts(); }

void stop() {
    State &g = state();
    if (!g.world) return;
    stop_scripts();
    close_renderer();
    reset_seam_caches();
    close_audio();
    if (g.sync) dai_doc_sync_destroy(g.sync);
    if (g.doc) dai_doc_destroy(g.doc);
    if (g.scene) dai_scene_destroy(g.scene);
    dai_destroy(g.world);
    g_state = State();
}

float advance(double dt) {
    State &g = state();
    float alpha = 1.0f;
    auto mark = std::chrono::high_resolution_clock::now();
    dai_advance(g.world, dt, &alpha);
    g.times.physics += since_ms(&mark);
    after_physics(dt);
    return alpha;
}

void step() {
    State &g = state();
    auto mark = std::chrono::high_resolution_clock::now();
    dai_step(g.world);
    g.times.physics += since_ms(&mark);
    after_physics(1.0 / (g.boot.tick_hz > 0 ? g.boot.tick_hz : 60));
}

dai_world *world() { return g_state.world; }
dai_scene *scene() { return g_state.scene; }
dai_doc *document() { return g_state.doc; }
dai_doc_sync *doc_sync() { return g_state.sync; }
dai_renderer *renderer() { return g_state.renderer; }
const dai_boot_config &boot() { return g_state.boot; }
PhaseTimes &phase_times() { return g_state.times; }
const std::vector<ScriptError> &script_errors() { return g_state.errors; }
const std::vector<Event> &events() { return g_state.events; }

void attach_window(dai_window *window) { g_state.input.window = window; }

bool set_key(const char *name, bool down) {
    uint32_t codes[2];
    const int n = key_codes(name, codes);
    if (!n) return false;
    // Scripted shift/ctrl/alt press the left key only.
    if (down) g_state.input.held.insert(codes[0]);
    else for (int i = 0; i < n; ++i) g_state.input.held.erase(codes[i]);
    return true;
}

void set_mouse(double dx, double dy, int buttons) {
    g_state.input.mouse_dx = dx;
    g_state.input.mouse_dy = dy;
    g_state.input.mouse_buttons = buttons;
}

bool mix_audio(float *out, uint32_t frames) {
    if (!g_state.audio) return false;
    dai_audio_render(g_state.audio, out, frames);
    return true;
}

}  // namespace daigame
