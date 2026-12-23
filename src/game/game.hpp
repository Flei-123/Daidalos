// The game session: one project, loaded and running, without any editor.
// Callers: examples/runtime_main.cpp (the shipped game, windowed or headless)
// and src/agent/ (the agent tool). One session per process.
#ifndef DAI_GAME_HPP
#define DAI_GAME_HPP

#include "daidalos.h"
#include "dai_doc.h"
#include "dai_render.h"
#include "dai_scene.h"
#include "dai_vfs.h"

#include <cstdint>
#include <string>
#include <vector>

namespace daigame {

struct Options {
    std::string project_dir;   // "" when the VFS was mounted from an archive
    std::string scene;         // VFS path; "" = what boot.cfg names
    std::string save_dir;      // "" = the session picks project_dir/saves
    bool render = false;       // create a renderer (needs a Vulkan device)
    uint32_t width = 0;        // 0 = what boot.cfg names
    uint32_t height = 0;
    bool open_audio_device = false;
    bool load_audio = false;
    // Seeded Math.random and a tick driven Date.now, so a run can be replayed.
    bool deterministic = false;
    uint32_t seed = 1;
};

struct Camera {
    dai_vec3 eye{};
    dai_vec3 look{};
    float fov = 60.0f;
};

// What a behaviour did that a test or an agent wants to see afterwards.
struct ScriptError {
    uint64_t tick;
    std::string script, phase, message, file;
    int line;
};

// "contact" and "audio" events. Contacts are recorded in deterministic runs.
struct Event {
    uint64_t tick;
    std::string kind;
    std::string a, b;           // node names, or the audio event name
    float value;                // impulse, or volume
};

// Accumulated milliseconds per phase since start().
struct PhaseTimes {
    double physics = 0, scripts = 0, sync = 0, materials = 0, lights = 0,
           audio = 0, render = 0;
};

typedef void (*LogSink)(void *user, const char *line);
void set_log_sink(LogSink sink, void *user);
void log(const char *fmt, ...);

// The VFS must already be mounted. Loads the scene; behaviours do not run yet
// so a host can open its window first (see begin_play).
bool start(const Options &options, std::string *error);
void begin_play();          // runs every behaviour's init()
void stop();                // releases everything; start() may be called again

// Wall clock driven: as many physics ticks as dt is worth. Returns the
// interpolation alpha for rendering.
float advance(double dt);
// Exactly one physics tick, for deterministic stepping.
void step();

Camera game_camera();       // the MainCamera node, or a framing of the scene
Camera framing_camera();    // sees everything, whatever cameras exist
// Render effects on top of what scene and scripts ask for, as text for
// dai_effects_parse(); empty takes them back. false = not understood.
bool override_effects(const std::string &text, std::string *error);
// Draws the world, the HUD and the post chain into the renderer's target.
bool render_frame(const Camera &camera, float alpha, bool draw_hud);

// ---- the running session, valid between start() and stop() -----------------
dai_world *world();
dai_scene *scene();
dai_doc *document();
dai_doc_sync *doc_sync();
dai_renderer *renderer();           // null without Options::render
const dai_boot_config &boot();
PhaseTimes &phase_times();
const std::vector<ScriptError> &script_errors();
const std::vector<Event> &events();

void attach_window(dai_window *window);   // keys and mouse of a player
bool set_key(const char *name, bool down);          // false: unknown key name
void set_mouse(double dx, double dy, int buttons);

// The position and rotation something really has right now.
int live_transform(dai_node node, dai_vec3 *pos, dai_quat *rot);
// Runs code in a console context with the same API behaviours see; the value
// of the last expression comes back as JSON.
bool eval(const std::string &code, std::string *json, std::string *error);
// Mixes `frames` stereo frames into `out`; false without an audio backend.
bool mix_audio(float *out, uint32_t frames);

}  // namespace daigame

#endif
