// The game session: one project, loaded and running, without any editor.
// Callers: examples/runtime_main.cpp (the shipped game, windowed or headless)
// and src/agent/ (the agent tool). One session per process.
#ifndef DAI_GAME_HPP
#define DAI_GAME_HPP

#include <chrono>
#include "dai_nav.h"
#include "daidalos.h"
#include "dai_doc.h"
#include "dai_environment.h"
#include "dai_lights_host.inl"
#include "dai_render.h"
#include "dai_scene.h"
#include "dai_vfs.h"
#include "gamepad.hpp"
#include "light/photo_sky.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

typedef struct dai_audio_backend dai_audio_backend;
#include "dai_uikit.h"

namespace daigame {

struct Options {
    std::string project_dir;   // "" when the VFS was mounted from an archive
    std::string scene;         // VFS path; "" = what boot.cfg names
    std::string save_dir;      // "" = the session picks project_dir/saves
    std::string save_root;     // an exported game: where every game has a folder of its own, by its title
    bool render = false;       // create a renderer (needs a Vulkan device)
    bool fine_light = false;   // as in dai_render_desc
    // Called every few ms while a scene loads: show a loading picture. Without it the load just waits.
    void (*on_loading)(float share, float seconds) = nullptr;
    // The renderer is there and nothing of the scene is loaded yet: the time to open the window.
    void (*on_renderer)() = nullptr;
    uint32_t width = 0;        // 0 = what boot.cfg names
    uint32_t height = 0;
    bool open_audio_device = false;
    bool load_audio = false;
    // Every run is deterministic: Math.random is seeded and Date.now counts
    // ticks, so seed + inputs rebuild any moment of it.
    uint32_t seed = 1;
    // Keep a history of contacts and sounds for a test or an agent to read.
    bool record_events = false;
    // Make the textures of the other scenes ready while this one runs: for whoever plays through all of them.
    bool prepare_ahead = false;
    // False: game.pause() does nothing, for whoever plays by ticks.
    bool pausable = true;
    // Game feel switches: "" or "on", "off", or e.g. "shake=off hitstop=off".
    std::string feel;
};

struct Camera {
    dai_vec3 eye{};
    dai_vec3 look{};
    float fov = 60.0f;              // vertical, degrees
    float roll = 0.0f;              // degrees, clockwise on screen is negative
    float shift = 0.0f;             // moves the picture up behind the lens, in halves of its height
    float near_plane = DAI_CAMERA_NEAR, far_plane = DAI_CAMERA_FAR;
};

// The up vector a camera's roll asks for.
dai_vec3 camera_up(const Camera &camera);

// What went wrong in a behaviour or with a model (phase "asset"), for a test or an agent to see afterwards.
struct ScriptError {
    uint64_t tick;
    std::string script, phase, message, file;
    int line;
};

// "contact", "audio", "win", "lose" and "progress" events; the first two only
// with Options::record_events.
struct Event {
    uint64_t tick;
    std::string kind;
    std::string a, b;           // node names, or the audio event name
    float value;                // impulse, or volume
};

// A sound the engine asked for by itself (a touch), for a film to mix.
struct Heard {
    uint64_t tick = 0;
    std::string event;
    float volume = 1, pitch = 1;
    dai_vec3 point{};
};
std::vector<Heard> take_heard();        // those since the last call
// The bank sound.build writes into a project, as a path inside it; empty when there is none.
std::string written_bank(const std::string &project);

// Accumulated milliseconds per phase since start().
struct PhaseTimes {
    double physics = 0, scripts = 0, sync = 0, materials = 0, lights = 0,
           audio = 0;
    double surroundings = 0;            // power, eyes, parts, floods and boats, before the scripts look
    double motion = 0;                  // touches, swarms, figures and what dangles, after them
    double emitters = 0;
    double water = 0, land = 0;         // its waves; ground, sky, air and what is scattered on it
    // the parts of drawing a picture: preparing it, reflection pictures, the frame itself
    double render = 0, reflections = 0, draw = 0;
    double ui = 0;                      // layout of the UI per tick
    double ui_paint = 0;                // its triangles, part of render
    uint64_t screen_pictures = 0;       // taken for screens in the scene, however many show each
};

typedef void (*LogSink)(void *user, const char *line);
void set_log_sink(LogSink sink, void *user);
void log(const char *fmt, ...);

// The VFS must already be mounted. Loads the scene; behaviours do not run yet
// so a host can open its window first (see begin_play).
bool start(const Options &options, std::string *error);
void begin_play();          // runs every behaviour's init()
// Every material and model of the project into the texture cache, used or not: what an export
// ships, so that nothing is compressed in the middle of a game.
void prepare_all_textures();
/* A scene load that drew after `since`: the longest the player saw no new picture during it.
 * False without such a load (or without Options::on_loading). */
bool load_since(std::chrono::steady_clock::time_point since, double *longest_gap_ms);
void stop();                // releases everything; start() may be called again

// Wall clock driven: as many ticks as dt is worth, each with the window's keys
// and mouse of that moment. Returns the interpolation alpha for rendering.
float advance(double dt);
// Exactly one tick: due recorded inputs, physics, behaviours. During a hit stop
// the world stands still and the tick counter with it.
void step();

// A game that defines paused() has a menu of its own: escape and leaving are its business.
bool has_menu();
bool paused();              // the menu is open, no tick passes
bool in_menu();             // a menu is open, paused or not: the pointer belongs to it
bool quit_asked();          // game.quit() was called
void ask_to_pause();        // the window lost the player: kit.gameMenu opens

Camera game_camera();       // the MainCamera node, or a framing of the scene
Camera framing_camera();    // sees everything, whatever cameras exist
// Render effects on top of what scene and scripts ask for, as text for
// dai_effects_parse(); empty takes them back. false = not understood.
bool override_effects(const std::string &text, std::string *error);

// Everything that lights the scene at this moment. Without an "environment" in
// the scene: a clear day with a sun; with one, only its own light nodes.
struct SceneLight {
    dai_environment environment = dai_environment_default();
    dai_host_sun sun;
    std::vector<dai_light> lamps;
    std::vector<dai_node> owners;       // the node of each lamp
    dailight::SkyDome dome;             // empty without a photographed sky
    float brightest_sky = 0;
};
SceneLight scene_light();
// The lamp group a node is baked and dimmed with, empty = none.
std::string light_group_of(dai_node node);
// False for what physics or a behaviour of its own moves.
bool stands_still(const dai_node_desc &node);

// Draws the world, the HUD and the post chain into the renderer's target.
// `still`: a finished photo instead of the next frame of a film.
bool render_frame(const Camera &camera, float alpha, bool draw_hud, bool still = false);
// Pictures that have to show what is there, not how the scene is lit (scene.check).
void set_inspection_light(bool on);
// The last frame was the picture of a paused world, only the menu over it is new.
bool shows_still();
void set_picture_size(int width, int height);   // what the UI is laid out for until the next picture

// ---- the UI for whoever cannot look (docs/UI.md) --------------------------
// Every element of the last tick's UI, in pixels of the picture.
std::vector<daiui::Element> ui_elements();
// The same action a player's click makes. False with the reason when a player could not click it.
bool ui_click(const std::string &id, std::string *error);
// A language for the running game; `table` replaces the project's (the pseudo language).
void set_language(const std::string &language, const std::string &table = std::string());
// The keys whose words do not fit the screen as a subtitle or a note at the largest settings.
std::vector<std::string> ui_fit_texts(const std::vector<std::pair<std::string, std::string>> &texts,
                                      int width, int height);
// The characters the UI font has no picture for, "" when all are there.
std::string ui_missing_glyphs(const std::string &text);
// While held, the screens in the scene keep their pictures: the exposures that make
// one picture of a film all see the same one.
void hold_screens(bool held);

// ---- the running session, valid between start() and stop() -----------------
dai_world *world();
dai_scene *scene();
dai_doc *document();
dai_doc_sync *doc_sync();
dai_renderer *renderer();           // null without Options::render
const dai_boot_config &boot();
PhaseTimes &phase_times();
// ms since the scene started, by script file: all nodes that run it together.
std::map<std::string, double> script_costs();
const std::vector<ScriptError> &script_errors();
const std::vector<Event> &events();

void attach_window(dai_window *window);   // keys and mouse of a player

// ---- inputs: all of them are recorded, at the current tick ----------------
bool set_key(const char *name, bool down);          // false: unknown key name
// What a gamepad reads right now (after shape_pad); recorded when it changed.
void set_pad(const PadState &pad);
void set_mouse(double dx, double dy, int buttons);
// Code typed into the console of a running game: part of the run like a key.
bool input_code(const std::string &code, std::string *json, std::string *error);

// ---- the run as data -------------------------------------------------------
// Physics, every node's transform and label, the script store and the outcome.
std::string state_checksum();
// Ticks of the whole run; the world's own count starts again in every scene.
uint64_t run_tick();
// Keys of the store that behaviours wrote to the disk nearly every tick; asked once, forgotten.
std::vector<std::string> take_chatty_keys();
// Scene, seed, script store at the start, every input and the current tick.
std::string save_state();

struct LoadReport {
    uint64_t tick = 0;
    std::string expected, actual;   // checksums; they differ after a code change
    bool matches() const { return expected == actual; }
};
// Rebuilds the run of a save_state() text by playing its inputs again.
bool load_state(const std::string &text, LoadReport *report, std::string *error);
// Goes to a tick of the current run, backwards by starting over. Recorded inputs
// after that tick stay and play on step() until a new input replaces them.
bool seek(uint64_t tick, std::string *error);
size_t pending_inputs();

// ---- what the game reports -------------------------------------------------
enum class Outcome { RUNNING, WON, LOST };
struct Goal {
    Outcome outcome = Outcome::RUNNING;
    std::string reason;
    double progress = 0;            // 0..1, as the game sees it
    dai_node player = DAI_INVALID_NODE;
    std::string controls;           // "walk", "look", "fly", "held" (docs/GAME_API.md); "" = the game did not say
    dai_node objective = DAI_INVALID_NODE;
    std::string words;              // what the player is told to do about it, as the game wrote it
    double facing = 0;              // kit.walk's opts.facing: where "w" leads
    // "look": what the mouse does. Radians it looks up, radians one pixel turns it.
    double pitch = 0, turn = 0;
    dai_node eyes = DAI_INVALID_NODE;   // the camera kit.use looks from
};
const Goal &goal();

// What the playtest bot sees of the kit, game_usables.cpp.
struct Usable {
    dai_node node = DAI_INVALID_NODE;
    std::vector<std::string> needs;     // all of them
    std::string gives, key = "e";
    double hold = 0;
    std::string tune;                   // answers to these notes ('s'hort, 'l'ong), not to a press
    double range = 0;                   // of the tune, metres
    bool hides = false;                 // a place creatures do not see into
    bool extra = false;                 // nobody needs it: a collectable
};
std::vector<Usable> usables();
// A creature as it is known to the scene (kit.enemy).
struct Creature {
    dai_node node = DAI_INVALID_NODE, target = DAI_INVALID_NODE;
    std::string mood;
    double sight = 0, fov = 0, hearing = 1;     // metres, degrees, factor
};
std::vector<Creature> creatures();
// What holds the player: a hiding place, a ride. DAI_INVALID_NODE: nothing does.
dai_node held_by();
uint64_t scene_began();                 // the tick; the same scene entered again is another visit
bool carries(const std::string &item);
struct Use { uint64_t seq = 0; bool locked = false; };    // seq 0: never
Use last_use(dai_node node);                               // only of the last ticks
const std::string &current_scene();
std::string node_name(dai_node node);
std::vector<dai_vec3> swarm_walkers(dai_node node);   // where they are now, empty for no swarm
dai_node node_named(const std::string &name);              // DAI_INVALID_NODE without one
// Nothing solid between `from` and the node; `self` does not count.
bool clear_line(dai_vec3 from, dai_node target, dai_node self);
bool clear_line(dai_vec3 from, dai_vec3 to, const std::vector<dai_node> &ignoring);
// Metres to the first solid thing on that line, negative when there is none.
float first_hit(dai_vec3 from, dai_vec3 to, const std::vector<dai_node> &ignoring);

// The walkable ground of the running game, as its behaviours configured it.
dai_nav *navigation();
dai_nav_result find_path(dai_vec3 from, dai_vec3 to, std::vector<dai_vec3> *points);

// The position and rotation something really has right now.
int live_transform(dai_node node, dai_vec3 *pos, dai_quat *rot);
// The joint matrices a posed model is drawn with right now (column major, model
// space), and where it stands. False for a node no behaviour has posed.
bool posed_skin_matrices(dai_node node, std::vector<float> *matrices, dai_vec3 *position, dai_quat *rotation);
// Runs code in a console context with the same API behaviours see; the value
// of the last expression comes back as JSON.
bool eval(const std::string &code, std::string *json, std::string *error);
// Mixes `frames` stereo frames into `out`; false without an audio backend.
bool mix_audio(float *out, uint32_t frames);
// Records what a run without a device mixes: "" starts, a path writes the WAV
// and stops. false: no sound bank, or nothing was recorded.
bool capture_audio(const std::string &path);
dai_audio_backend *audio_backend();     // NULL: the game has no sound bank

}  // namespace daigame

#endif
