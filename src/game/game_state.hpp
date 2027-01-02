// Internal state shared by the src/game/ translation units.
#ifndef DAI_GAME_STATE_HPP
#define DAI_GAME_STATE_HPP

#include "pose_mix.hpp"
#include "figure/lean.hpp"
#include "between/between_ticks.hpp"
#include "between/last_frame.hpp"
#include "face/game_faces.hpp"
#include "ride/ride.hpp"
#include "figure/figure.hpp"
#include "figure/tentacle.hpp"
#include "float/float.hpp"
#include "game.hpp"
#include "glow_plate.hpp"
#include "land_state.hpp"
#include "sea/sea.hpp"
#include "timeline.hpp"
#include "light/baked_light.hpp"
#include "dai_particles.h"

#include <future>
#include "power/game_power.hpp"
#include "flood/game_flood.hpp"
#include "destruction/breakable.hpp"
#include "wildfire/wildfire.hpp"
#include "parts/parts.hpp"
#include "game_cutscene.hpp"
#include "eyes.hpp"
#include "shapes/worn_meshes.hpp"
#include "loading.hpp"
#include "decals/decals.hpp"
#include "swarm/swarm_steer.hpp"
#include "touch/touch.hpp"
#include "face/gaze_track.hpp"
#include "walk/clip_walk.hpp"

#include "dai_audio.h"
#include "sound_state.hpp"
#include "still_picture.hpp"
#include "dai_doc.h"
#include "dai_font.h"
#include "dai_gltf.h"
#include "dai_nav.h"
#include "dai_scene.h"
#include "dai_script.h"
#include "voice_lines.hpp"
#include "dai_ui.h"
#include "dai_vfs.h"

#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <chrono>
#include <memory>
#include <vector>

namespace daiui { struct Value; struct Action; }

namespace daigame {

// Milliseconds since `mark`, which moves to now: for PhaseTimes.
inline double since_ms(std::chrono::high_resolution_clock::time_point *mark) {
    const auto now = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - *mark).count();
    *mark = now;
    return ms;
}

struct GameUi;
// An action of the player or of ui.click, recorded and handed to the behaviours.
void deliver_ui_action(const daiui::Action &action);

// The MainCamera node's view, whatever a sequence shows.
Camera node_camera();
// A key or its pad button as behaviours read it, also while a sequence holds the input.
bool script_key_down(const char *name);


// What one of the two kinds of picture shows of the UI, ready to draw.
struct UiPicture {
    std::vector<dai_ui_vertex> vertices;
    std::vector<uint32_t> counts;
    std::vector<dai_texture> textures;
};

// Who asked for which render effects, see game_effects.cpp.
struct EffectLayers {
    std::map<std::string, std::string> script;      // fx.set(), by field
    std::string sequence;       // the sequence playing now; `host` wins over it
    std::string host;
    std::string applied;        // what the renderer was last told
    dai_effects resolved{};     // the text above, parsed: the look for the post chain
};

// The swing of a posed node's chains and the lean of its spine, from tick to tick.
struct Secondary {
    const dai_model *model = nullptr;
    daifigure::Skeleton skeleton;
    daifigure::SpringRig springs;
    int spine = -1;
    daifigure::SpringState swing;
    daifigure::LeanState lean;
    daifigure::Root root;
    float tick_seconds = 0;
};

// A skinned model's node and the moment of the clip it is shown in.
struct ScenePose {
    int clip = 0;
    float seconds = 0;
    ClipMix mix;
    bool timed = false;                 // the author said when in the clip it is
    bool paced = false;                 // kit.clip got a speed
    uint32_t first = 0, count = 0;      // its pieces among State::instances
};

struct Input {
    dai_window *window = nullptr;   // null = only the scripted keys exist
    std::set<uint32_t> held;        // scripted keys that are down
    double mouse_dx = 0, mouse_dy = 0;
    int mouse_buttons = 0;
    int mouse_have = 0, mouse_last_x = 0, mouse_last_y = 0;
    PadState pad;                   // connected and axes; the buttons are in `held`
    // Window keys that were down while a save loaded: ignored until released,
    // or the key that asked for the load would ask again on the first tick.
    std::set<std::string> held_back;
};

struct RunningScript {
    dai_script *script;
    std::string path;
    dai_node node;
    double spent = 0;       // ms in its hooks, see script_costs()
};

struct MaterialCache {
    std::vector<std::pair<dai_node, dai_material>> painted;
    std::map<std::string, dai_material> resolved;       // by .daimat, until the next rebuild
    std::string assets_dir;
    uint64_t frame = 0, count_frame = 0;
    uint32_t nodes = 0, cached_count = 0;
    bool blockout_dirty = true;
    bool stale = true;                  // a node was given another material
    bool reported = false;
};

struct LightCache {
    std::vector<dai_node> nodes;        // those that carry a light
    std::vector<dai_node> glows;        // and those that glow
    std::vector<dai_node> strings;      // and strings of lights
    std::vector<dai_node> dirt;         // and dirty ground
    std::vector<dai_node> slime;
    std::vector<dai_node> decals;
    std::vector<dai_node> screens;      // and those that show a picture
    SceneLight shown;                   // as of the last frame
    dai_node surroundings = DAI_INVALID_NODE;   // the one with an environment
    uint64_t frame = 0;
    uint64_t lamps = 0;                 // dai_doc_lamp_revision the lists were read at
};

// The .light file next to the scene, see game_baked_light.cpp.
struct WornLight {
    std::string path;                   // of the file it was looked for in, read once
    dailight::BakedLight own;           // of the scene itself; kept whole while it has parts
    dailight::BakedLight light;         // what is on: without its pictures once they are on the GPU
    std::vector<dai_mesh> meshes;       // per BakedLight::meshes, 0 = not made yet
    bool parts_changed = false;         // a part with its own light came or went
    bool just_put_on = false;           // in this picture: an upload, keep other big work away
    std::future<dailight::BakedLight> merging;  // reads `own`: wait for it before that goes
};

// One part of a glowing model, see game_glow.cpp.
struct GlowPiece {
    bool shell = false;                 // the glass around it, else the core
    float strength = 0;                 // emissive that shows the map at brightness 1
    dai_mesh mesh = 0;
    dai_texture map = 0;
    dai_material material = 0;
    dai_material_desc look{};
};
struct WornGlow {
    std::string key;                    // what it was made of
    dai_node node = DAI_INVALID_NODE;
    std::vector<dai_render_part> parts; // what the node wears instead of its model
    std::vector<GlowPiece> pieces;
    GlowPlate plate;
};

// The photographed sky, see game_sky.cpp.
struct WornSky {
    std::string path;                   // read once, also when that failed
    bool loaded = false;
    dailight::PhotoSky sky;
};

// The nodes that show a live picture, see game_screens.cpp.
struct ScreenFace {
    bool known = false;
    dai_vec3 middle{};
    float radius = 0;
    dai_vec3 front{};                   // 0 = seen from all sides
};
// The glass of a mirror, as who stands in front of it sees it (mirrors.cpp).
struct MirrorPane {
    dai_vec3 middle{}, right{}, up{}, front{};      // front 0 = the node is no model
    float half_width = 0, half_height = 0;
};
struct WornScreen {
    std::string key;                    // what it was made of
    dai_node node = DAI_INVALID_NODE;
    std::string name;                   // of its material, which no other screen has
    std::vector<dai_render_part> parts; // what the node wears instead of its model, none for a shape
    dai_material material = 0;
    dai_texture display = 0;
    ScreenFace face;
    MirrorPane pane;
    std::vector<dai_mesh> glass;        // of a mirror, made for it
    long long shown = -1;               // the picture it shows, counted from the start of the run
};

// Whether the pictures for smooth surfaces are taken, see game_reflections.cpp.
struct Reflections {
    std::string scene;                  // they were taken for
    bool boxes_changed = false;         // a part brought or took some
};

struct Shake {
    float strength = 0;         // metres at the start
    int ticks = 0, left = 0;
    dai_vec3 before{}, now{};   // what the picture is moved by at the last two ticks
};

// The nodes that let go of particles, see game_emitters.cpp.
struct WornEmitter {
    dai_node node = DAI_INVALID_NODE;
    dai_emitter emitter = 0;
    bool on = false;
};

// The walkers of a swarm node, see swarm/game_swarm.cpp.
struct WornSwarm {
    std::vector<Walker> walkers;
    bool started = false;
};

// Everything that starts over with a run. Reset as a whole by unload_run().
struct Run {
    DestructionRun destruction; // kit.breakable, see destruction/
    WildfireRun wildfire;       // kit.wildfire
    dairide::State ride;       // who stands on which moving floor
    Figures figures;           // kit.figure, see figure/
    Tentacles tentacles;       // kit.tentacle, see figure/tentacle.hpp
    ClipWalks walks;           // walk clips on moving nodes, see walk/
    GazeTracks gazes;          // what faces looked at lately, see face/gaze_track.hpp
    std::map<dai_node, daifloat::Floating> floating;
    Goal goal;
    int freeze = 0;             // hit stop: ticks still to skip
    bool frozen = false;        // the last tick was one of them
    Shake shake;
    std::string save_request, load_request;     // handled between two ticks
    bool restart_request = false;
    std::string scene_request;
    double accumulator = 0;
    bool replaying = false;     // fast forwarding: no sound, no save or load
    bool playing = false;       // behaviours have started
    bool paused = false;        // only paused() of behaviours runs, no tick passes
    bool in_menu = false;       // a menu is open although ticks pass (the title over a scene of its own)
    bool pause_asked = false;   // by the window, answered by game.pauseAsked()
    LandRun land;
    // Store keys that are not written to disk, see game_store.cpp.
    std::map<std::string, std::string> memory;
    // As the behaviours set them up, see game_nav.cpp.
    dai_nav_settings nav_settings = dai_nav_settings_default();
    std::map<dai_node, dai_nav_role> nav_roles;
    TouchMemory touch;
    std::map<dai_node, WornSwarm> swarms;
    SoundScene sounds;
    PowerRun power;
    FloodRun flood;
    EyesRun eyes;
    CutsceneRun cutscene;
    LaidDecals decals;          // by behaviours
    PartsRun parts;             // scene files loaded on top of this one
};

struct Feel {
    bool shake = true, hitstop = true, particles = true, sound = true;
};


struct State {
    Options options;
    dai_boot_config boot{};
    dai_world *world = nullptr;
    dai_scene *scene = nullptr;
    dai_doc *doc = nullptr;
    dai_doc_sync *sync = nullptr;
    dai_node camera = DAI_INVALID_NODE;
    std::string save_dir;

    dai_renderer *renderer = nullptr;
    std::string render_problem;         // of the last frame, told once
    uint32_t refusals_seen = 0;         // of the renderer, see report_shortage
    bool warm_due = false;              // a scene was loaded: build its pipelines before drawing it
    bool inspecting = false;            // pictures are lit neutrally, see set_inspection_light
    std::unordered_map<std::string, dai_model *> models;
    ClipGaits gaits;           // per model and clip, see walk/
    std::set<std::string> failed_assets;
    std::vector<dai_render_instance> instances;
    std::vector<uint32_t> owners;       // whose each of them is, see daibetween::Drawn
    std::vector<float> joints;          // of the skinned ones among them, 4x4 each
    std::vector<float> face_weights;    // of those with a face, see daibetween::Drawn
    KeptTicks ticks;
    LastFrame last_frame;
    StillPicture still;                 // of a paused game

    std::shared_ptr<GameUi> ui;                     // game_ui.cpp
    float view_width = 0, view_height = 0;          // of the player's picture, pixels

    Input input;
    std::vector<RunningScript> scripts;

    dai_audio_backend *audio = nullptr;
    VoiceLines voices;                  // synthesised lines, see game_voice.cpp
    bool audio_paused = false;          // what the mixer was told last, see game_audio.cpp
    bool audio_reported_ok = false;
    std::set<std::string> audio_reported_bad;   // events that did not start
    std::string music_name;             // the set audio.music() started
    double audio_frames_due = 0;        // headless mixing, see game_audio.cpp
    bool capturing = false;
    std::vector<float> capture;         // interleaved stereo, 48 kHz

    dai_postfx fx{};
    bool fx_on = false;
    float flash_decay = 0.0f;
    long grain_number = -1;             // seed_grain(); -1 = the tick
    EffectLayers effects;

    bool sync_changed = true;
    MaterialCache materials;
    LightCache lights;
    WornLight baked;
    Reflections reflections;
    WornSky sky;
    GroundCache ground;
    SeaCache sea;
    std::vector<WornScatter> scatters;
    std::vector<WornGlow> glows;
    std::vector<WornMeshes> strings_of_light;
    std::vector<WornMeshes> dirty_grounds;
    std::vector<WornMeshes> slimes;
    std::vector<WornScreen> screens;
    bool screens_held = false;          // hold_screens()
    bool filming = false;               // a film directs the run (restart_take)
    std::map<dai_node, ScenePose> poses;    // see staging.hpp
    std::map<dai_node, Secondary> secondary;    // what swings and leans on them, see secondary.hpp
    FaceNodes faces;
    PhaseTimes times;
    Loading loading;

    Run run;
    std::string scene_path;     // the scene that is loaded; boot.scene is where a run begins
    uint64_t tick_base = 0;     // ticks spent in scenes before this one, see run_tick()
    dai_nav *nav = nullptr;    // of this world, made on first use
    Feel feel;
    dai_vec3 viewer{};          // the film camera, what a swarm calls "camera"
    bool has_viewer = false;
    dai_particles *particles = nullptr;
    std::vector<WornEmitter> emitters;
    uint64_t emitters_seen_at = 0;          // document revision when they were last looked for
    Timeline timeline;
    std::map<std::string, std::string> store_origin;    // script store when the run began

    bool quit_asked = false;
    std::vector<ScriptError> errors;
    std::vector<Event> events;
    std::vector<Heard> heard;               // touches, waves and thunder of this run, with record_events
    dai_script *console = nullptr;   // the eval() context
};

State &state();

// VFS paths are forward slashed and relative.
std::string dir_of(const std::string &path);
std::string join_rel(const std::string &base, const std::string &rel);
std::vector<dai_node> all_nodes(const dai_doc *doc);

bool load_scene(dai_doc *doc, const std::string &vpath, std::string *error);
void fix_blockout_extents(dai_doc *doc);

uint32_t resolve_asset(const char *path, dai_render_part *out, uint32_t max, void *user);
std::vector<dai_render_part> model_parts(const char *asset);
std::string asset_file(const std::string &asset);        // the VFS path of the model a node names
void release_assets(const std::set<std::string> &keep = {});    // by VFS path
void add_worn_materials(std::set<std::string> *names);          // .daimat the loaded models wear
void release_materials(const std::set<std::string> &keep);      // project materials not in it
// Gives back what the scene being left held and `next` does not name (scene_resources.cpp).
void release_left_scene(const dai_doc *next);
void announce_asset(const std::string &file);           // its pictures, see loading.cpp
void announce_material(const std::string &name);
bool prewarm_asset(const char *asset);     // loads its model if it is not there; true if it did
void prewarm_material(const std::string &list);     // the first .daimat of a node's list
void warm_pipelines();      // once the scene is set up for drawing: builds what it can ask for
void rebuild_reverb_zones();

dai_vec3 rotate(dai_quat q, dai_vec3 v);
void live_set_transform(dai_node node, const dai_vec3 *pos, const dai_quat *rot);
// The bodies of a node and of everything under it: the whole object.
// Riding on moving floors (game_ride.cpp): the parts of one tick.
void update_floats(double dt);    // nodes with float.enabled, once per tick
void ride_step();                // dai_step with floors and parts in place
void ride_carry();               // after scripts moved floors
void ride_settle();              // end of the tick
dai_vec3 ride_momentum(dai_node n);     // floor speed an airborne rider kept
bool ride_standing(dai_node n);
bool ride_moved(dai_node n, dai_vec3 *out);     // by itself in the last tick; only what a script steers
float ride_take_turn(dai_node n);       // yaw the floor turned it since last asked

void bodies_under(dai_node node, std::vector<dai_body> *out);
void release_navigation();
dai_model *node_model(dai_node node);    // of its asset, null without a renderer

const dai_script_node_host *node_host();
const dai_script_play_host *play_host();
const dai_script_audio_host *audio_host();
const dai_script_voice_host *voice_host();
double start_music(const char *name, double intensity);     // 0 = no such set
void record_sound_event(const char *kind, const std::string &name, const std::string &detail, double value);
void record_music_changes();                                // bar lines into the event log
// game_sound_scene.cpp: nodes, walls and reverb zones
void track_sound(uint32_t handle, dai_vec3 position, dai_node follow);
void update_sound_scene(double dt);
void clear_sound_scene();
// audio.play() of a behaviour, for the engine's own sounds.
// Starts an event as audio.play does (follow, walls, record).
double play_sound(const char *event, const dai_script_sound &sound);
void play_at(const char *event, const double *pos, double volume, double pitch);
void sound_at(const Heard &sound);      // the same, and a film mixes it later (touch/touch_sound.cpp)
const dai_script_fx_host *fx_host();
const dai_script_game_host *game_host();
double tick_seconds();                  // length of one tick
void sample_window();                   // window keys, mouse and gamepad become inputs
void apply_due_inputs();

bool load_run(const std::string &scene, std::string *error);   // a new world with this scene
void finish_load();                     // after the renderer exists or was kept
void unload_run();
void handle_requests();                 // game.changeScene() / save() / load() / restart()
void change_scene(const std::string &scene);
void enter_scene(const std::string &scene);    // notes which one is loaded
bool has_scene_of(const std::map<std::string, std::string> &memory);    // the one that run was in
void release_land();
void hold_back_window_keys();
void restart_fresh();                   // the level again, with an empty history
void fast_forward(uint64_t tick);

std::map<std::string, std::string> read_store(const std::string &dir);
void write_store(const std::string &dir, const std::map<std::string, std::string> &values);
void bind_store(dai_script *s);
// One value of the store, as a behaviour would write and read it.
std::string pick_save_dir(const Options &options, const std::string &title);
bool store_put(const std::string &key, const std::string &value);
std::string store_take(const std::string &key);
std::map<std::string, std::string> memory_across_scenes(const std::map<std::string, std::string> &memory);

void parse_feel(const std::string &text);
bool consume_freeze();                  // true: this tick stands still
void advance_feel();
void game_shake(double strength, int ticks);
void game_freeze(int ticks);
void game_burst(const char *preset, dai_vec3 position);
dai_vec3 shake_offset(float alpha);
void draw_particles(const Camera &camera, float alpha);
dai_particles *particles();             // of this run, made when first asked for
void prepare_other_scenes();            // texture_ahead.cpp: while a scene runs, with Options::prepare_ahead
void stop_preparing();
void expect_emitters();                 // as early as possible: the pictures of their smoke and flames
void start_emitters();                  // after loading: those with a warmup have been going for a while
void release_emitters();                // a new run begins with clear air and the same eddies
void update_emitters(double dt);        // once per tick, moves all particles
// A cloud of dust about `size` metres wide. `like` is an emitter node to copy (its burst,
// its look) or 0 for the built-in dust; `count` 0 takes its own burst. `variety` keeps
// two clouds from looking alike.
void puff_dust(dai_node like, dai_vec3 at, float size, uint32_t count, uint32_t variety);
void release_blockouts();

void open_audio();
void close_audio();
float music_share();                    // what a pause leaves of the music's volume
void update_audio(double dt);           // once per tick
void start_scene_audio();               // "play on start" sources
void silence_audio();                   // the run ends, the bank stays

void start_scripts();
void start_node_scripts(const std::vector<dai_node> &nodes);
void stop_node_scripts(const std::set<dai_node> &nodes);
void run_scripts(double dt, const char *hook);     // frame(), or paused() during a pause
void stop_scripts();
void record_script_error(const std::string &script, const char *phase,
                         const std::string &message);

bool open_renderer(std::string *error);
void release_ui();                      // game_ui.cpp: with the renderer, its textures go
void forget_ui_run();                   // game_ui.cpp: the run ends, the renderer stays
void close_renderer();
// All that the things of the scene wear, and the shapes the engine makes beside them:
// materials, baked light, glow, power, pictures. Before anything lists them.
void dress_scene(const Camera &camera, float alpha);
void apply_materials(bool entities_changed);
void reset_seam_caches();
void apply_lights(float alpha, const dai_vec3 &eye);
// Dresses the glowing nodes among `nodes` and adds the lamps that carry their light.
void apply_glows(const std::vector<dai_node> &nodes, std::vector<dai_light> *lamps);
void release_glows();
void apply_light_strings(const std::vector<dai_node> &nodes, double moment, std::vector<dai_light> *lamps);
void update_swarms(double dt);              // once per tick
void apply_dirt(const std::vector<dai_node> &nodes);
// Sets how bright each lamp group of the baked light burns, game_lamp_groups.cpp.
void dim_lamp_groups(const std::vector<dai_light> &lamps, const std::vector<dai_node> &owners);
void apply_slime(const std::vector<dai_node> &nodes, double moment, const dai_vec3 &eye);
void apply_decals(const std::vector<dai_node> &nodes, float alpha);     // after the instances: it needs what they stand on
uint32_t add_made_shapes(uint32_t count);       // strings and dirt to the instances; returns the new count
uint32_t add_fresh_shapes(uint32_t count);      // slime likewise: its mesh lives for one picture, so no tick may keep it
void release_made_shapes();
void place_worn(dai_node node, WornMeshes *worn);   // where the node stands now
const dailight::PhotoSky *photo_sky(const dai_environment &env);
void light_from_sky(const dailight::PhotoSky &sky, SceneLight *light);
void release_sky();
void apply_baked_light(bool entities_changed);
void release_baked_light();

// The land, see game_land.cpp.
bool land_record(dai_node node, dai_node_desc *out);    // false: hidden or not one of them
bool read_land_file(const char *name, std::vector<uint8_t> *out, std::string *error);
void follow_ground();                   // run.land.ground is where the terrain node is now
void update_land(double dt);            // after loading and once per tick
bool water_now(dai_water_desc *out, float alpha = 1.0f);    // false: there is none
void apply_ground();
void apply_water(float alpha);
void apply_air(float alpha);            // sky and air; after apply_lights()
// Seconds from the last tick to the moment on screen; negative in a live game,
// which draws between the last two ticks.
double since_tick(float alpha);
double land_seconds(double late);       // since the run began, `late` ones after the last tick
void apply_scatters();
void release_scatters();
void release_land();
float land_reach(dai_vec3 from);        // metres to its farthest corner, 0 = no terrain
bool land_box(dai_node node, dai_vec3 *middle, dai_vec3 *half);     // around what the node shows
dai_material project_material(const std::string &name);            // 0 = the project has no such .daimat
bool material_as_layer(const std::string &name, dai_terrain_layer *layer);

void apply_reflections(bool still);
void release_reflections();
void light_for_inspection(const Camera &camera);
// The document's UI and what the behaviours asked for, on one screen of the scene
// or, with DAI_INVALID_NODE, over the player's picture.
UiPicture lay_out_ui(dai_node screen, float width, float height);
void draw_ui(const UiPicture &ui);
Camera camera_of(dai_node node);
bool is_main_camera(const dai_node_desc &node);
void dress_screens();   // after apply_lights(), before the instances are collected
// Takes the pictures that are due on screens `camera` sees, of the scene as it is set
// up by now; `count` instances of it are in State::instances.
void refresh_screens(const Camera &camera, float alpha, uint32_t count, bool still);
void release_screens();
void apply_postfx();    // the scripts' fx.* plus the look of the render effects
void hide_posed_nodes();
// Appends the posed models behind the scene's `count` instances; the new count.
uint32_t add_posed_models(uint32_t count, float alpha);
void update_figure_motion(double dt);    // once per tick: what faces look at, how far walkers got
dai_vec3 viewer_eye();                  // what a swarm and a face call "camera"
void load_strings(const std::string &language, const std::string &table = std::string());
// "@key" to the words of the loaded language; anything else is already the words.
std::string translate(const std::string &text, const daiui::Value *args = nullptr);
std::string current_language();     // "" before load_strings
void advance_postfx(double dt);
int set_script_effect(const char *key, const char *value, void *user);
void clear_script_effects();
std::string wanted_effects();       // as text, all layers of them
void apply_effects();

}  // namespace daigame

#endif
