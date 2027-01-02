// Session lifecycle: load, run, tear down.
#include "game_state.hpp"
#include "game_net.hpp"
#include "hitbox_file.hpp"
#include "secondary.hpp"
#include "flood/dive_sound.hpp"
#include "game_ui.hpp"
#include "key_names.hpp"

#include "../dai_parallel.hpp"
#include "dai_project.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <mutex>

namespace daigame {
namespace {

LogSink g_sink = nullptr;
void *g_sink_user = nullptr;
State g_state;

const uint32_t MAX_CONTACTS_PER_TICK = 256;
const int SKIP_TICKS_PER_FRAME = 30;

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
        char err[256] = { 0 };
        dai_project *project = dai_project_open(g.options.project_dir.c_str(), err, sizeof(err));
        if (!project) log("project settings: %s - using the defaults", err);
        g.boot = dai_project_boot_config(project);
        dai_project_close(project);
        log("no %s - starting %s at %dx%d", DAI_PACK_BOOT_PATH, g.boot.scene,
            g.boot.width, g.boot.height);
    }
    if (!g.options.scene.empty())
        std::snprintf(g.boot.scene, sizeof(g.boot.scene), "%s", g.options.scene.c_str());
    log("boot: scene='%s' title='%s' %dx%d msaa=%d tick=%dHz physics=%d",
        g.boot.scene, g.boot.title, g.boot.width, g.boot.height, g.boot.msaa,
        g.boot.tick_hz, g.boot.physics_backend);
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
    if (!body) return "world";
    const dai_node node = dai_doc_sync_node_of_body(state().sync, body);
    return node != DAI_INVALID_NODE ? node_name(node) : "?";
}

// Only collected on request: a shipped game has no use for the names.
void record_contacts() {
    State &g = state();
    dai_contact contacts[MAX_CONTACTS_PER_TICK];
    // The answer is how many there are, which can be more than fit.
    const uint32_t n = std::min<uint32_t>(dai_poll_contacts(g.world, contacts, MAX_CONTACTS_PER_TICK),
                                          MAX_CONTACTS_PER_TICK);
    for (uint32_t i = 0; i < n; ++i) {
        // Resting contacts report no impulse and would fill the log every tick.
        if (contacts[i].impulse <= 0.0f) continue;
        g.events.push_back(Event{ run_tick(), "contact",
                                  node_name_of_body(contacts[i].a),
                                  node_name_of_body(contacts[i].b), contacts[i].impulse });
    }
}

void after_physics(double dt) {
    State &g = state();
    auto mark = std::chrono::high_resolution_clock::now();
    if (g.options.record_events) record_contacts();
    ui_before_scripts();
    update_power();         // behaviours see this tick's grid
    update_eyes();
    update_parts();         // before anything looks for the nodes it brings
    // Lifts and boats move here, so that riders are in place when frame() looks.
    update_flood(dt);
    update_floats(dt);
    g.times.surroundings += since_ms(&mark);
    run_scripts(dt, "moveFloors");
    if (dai_doc_sync_apply(g.sync) != 0) g.sync_changed = true;
    ride_carry();
    run_scripts(dt, "frame");
    g.times.scripts += since_ms(&mark);
    ui_after_scripts(dt);
    g.times.ui += since_ms(&mark);
    update_touches();
    update_swarms(dt);
    update_figure_motion(dt);
    update_secondary(dt);   // after the scripts chose clips and places
    g.times.motion += since_ms(&mark);
    if (dai_doc_sync_apply(g.sync) != 0) g.sync_changed = true;
    ride_carry();
    ride_settle();
    update_destruction(dt);
    update_wildfires();
    update_land(dt);
    g.times.sync += since_ms(&mark);
    advance_postfx(dt);
    advance_feel();
    update_emitters(dt);
    g.times.emitters += since_ms(&mark);
    update_dive_sound();
}

}  // namespace

State &state() { return g_state; }

double tick_seconds() {
    const int hz = state().boot.tick_hz;
    return 1.0 / (hz > 0 ? hz : 60);
}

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
    static std::mutex one_at_a_time;        // the sound is loaded beside the scene
    const std::lock_guard<std::mutex> lock(one_at_a_time);
    if (g_sink) g_sink(g_sink_user, line);
}

bool load_run(const std::string &scene, std::string *error) {
    State &g = state();
    if (!create_world(error)) return false;
    std::string load_error;
    const bool another = !g.scene_path.empty() && g.scene_path != scene;
    enter_scene(scene);
    open_loading();
    bool read = false;
    load_beside([&] { read = load_scene(g.doc, scene, &load_error); });
    if (!read) {
        if (error) *error = "cannot load " + scene + ": " + load_error;
        return false;
    }
    if (another) release_left_scene(g.doc);
    log("scene '%s': %u nodes", scene.c_str(), dai_doc_count(g.doc));
    return true;
}

void finish_load() {
    State &g = state();
    expect_emitters();
    expect_touch_effects();
    g.warm_due = true;
    begin_loading();
    if (g.renderer) dai_doc_sync_resolver(g.sync, resolve_asset, nullptr);
    // Without a renderer too: what one bumps into must not depend on drawing.
    dai_doc_sync_hitboxes(g.sync, resolve_hitbox, nullptr);
    fix_blockout_extents(g.doc);
    dai_doc_sync_apply(g.sync);
    start_parts();
    load_beside([] { update_land(0); });   // heights and what stands on them
    start_emitters();
    log("live: %u entities", dai_scene_count(g.scene));
}

// The renderer, its models and material textures, the window and audio stay.
void unload_run() {
    State &g = state();
    stop_scripts();
    silence_audio();
    release_navigation();
    release_blockouts();
    if (g.sync) dai_doc_sync_destroy(g.sync);
    if (g.doc) dai_doc_destroy(g.doc);
    if (g.scene) dai_scene_destroy(g.scene);
    if (g.world) dai_destroy(g.world);
    g.sync = nullptr;
    g.doc = nullptr;
    g.scene = nullptr;
    g.world = nullptr;
    g.camera = DAI_INVALID_NODE;
    g.materials = MaterialCache();
    g.lights = LightCache();
    g.input.held.clear();
    g.input.mouse_dx = g.input.mouse_dy = 0;
    g.input.mouse_buttons = 0;
    g.input.pad = PadState();
    release_ui();               // its layers, focus and project style belong to this run
    g.errors.clear();
    g.events.clear();
    g.heard.clear();
    g.has_viewer = false;
    g.fx = dai_postfx{};
    g.fx_on = false;
    g.flash_decay = 0;
    g.effects.script.clear();
    g.effects.sequence.clear();
    g.effects.applied.clear();
    g.effects.resolved = dai_effects{};
    g.poses.clear();
    g.secondary.clear();    // a new run swings from rest
    g.sync_changed = true;
    release_emitters();
    release_screens();
    release_dive_sound();
    release_parts();
    release_rubble_meshes();
    g.still = StillPicture();
    g.run = Run();
}

bool start(const Options &options, std::string *error) {
    stop();
    State &g = state();
    g.options = options;
    read_boot_config();
    g.save_dir = pick_save_dir(options, g.boot.title);
    log("save dir: %s", g.save_dir.c_str());
    parse_feel(options.feel);
    g.store_origin = read_store(g.save_dir);
    // Beside the rest, for decoding the sounds takes as long as that. A script that
    // plays in init() has its backend: scripts start in begin_play().
#ifdef __EMSCRIPTEN__
    // Web Audio exists on the page's own thread only: the device opens when it is waited for
    std::future<void> audio = std::async(std::launch::deferred, open_audio);
#else
    std::future<void> audio = std::async(daipar::workers() > 1 ? std::launch::async : std::launch::deferred, open_audio);
#endif
    load_strings(g.boot.language);   // headless runs need the words too (ui.dump)
    if (!load_run(g.boot.scene, error)) return false;
    if (options.render && !open_renderer(error)) return false;
    audio.get();
    finish_load();
    g.view_width = (float)(options.width ? options.width : (uint32_t)g.boot.width);
    g.view_height = (float)(options.height ? options.height : (uint32_t)g.boot.height);
    return true;
}

// There is no play button: after this the behaviours run.
void begin_play() {
    state().run.playing = true;
    start_scene_audio();
    start_scripts();
}

void stop() {
    State &g = state();
    if (!g.world && !g.renderer) return;
    stop_preparing();
    close_net();
    unload_run();
    close_renderer();
    reset_seam_caches();
    close_audio();
    g_state = State();
}

float advance(double dt) {
    State &g = state();
    const double step_dt = tick_seconds();
    const int max_catch_up = 8;     // a hitch must not become a death spiral
    g.run.accumulator += dt;
    for (int n = 0; g.run.accumulator >= step_dt && n < max_catch_up; ++n) {
        sample_window();
        g.run.accumulator -= step_dt;
        step();
    }
    if (g.run.accumulator >= step_dt) g.run.accumulator = 0;
    // A skip is time run fast, not left out: the state is the watched one.
    for (int n = 0; cutscene_hurry() && n < SKIP_TICKS_PER_FRAME; ++n) {
        g.run.replaying = true;         // unheard
        step();
        g.run.replaying = false;
    }
    // Between two ticks there is something to blend, during a pause there is not.
    return g.run.paused ? 1.0f : (float)(g.run.accumulator / step_dt);
}

void step() {
    State &g = state();
    apply_due_inputs();
    const NetTick net;
    auto mark = std::chrono::high_resolution_clock::now();
    update_audio(tick_seconds());       // also during a hit stop: music goes on
    g.times.audio += since_ms(&mark);
    if (g.run.paused) {
        ui_before_scripts();
        run_scripts(tick_seconds(), "paused");
        g.times.scripts += since_ms(&mark);
        ui_after_scripts(tick_seconds());
        g.times.ui += since_ms(&mark);
        handle_requests();
        return;
    }
    g.run.frozen = consume_freeze();
    if (g.run.frozen) return;
    cutscene_before_tick();
    ride_step();
    g.times.physics += since_ms(&mark);
    after_physics(tick_seconds());
    cutscene_after_tick();
    handle_requests();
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

bool mix_audio(float *out, uint32_t frames) {
    if (!g_state.audio) return false;
    dai_audio_render(g_state.audio, out, frames);
    return true;
}

}  // namespace daigame
