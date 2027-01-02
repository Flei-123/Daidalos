// runtime_main.cpp - the shipped game. The same engine, without the editor.
//
// This is the OTHER half of the export. tools/build_runtime.sh compiles this
// file into a runtime template; dai_project_export copies that template and
// appends the project archive to the copy. What starts on the other person's
// machine is this program, reading its own tail.
//
//   MyGame.exe                       the export: archive is inside the file
//   daidalos_runtime <project-dir>   development: read the project off disk
//   daidalos_runtime <game.dpk>      a standalone archive next to the runtime
//   daidalos_runtime --headless 120  no window: mount, load, simulate, report
//   ... --shot frame.ppm             render one frame off screen and write it
//   ... --headless 2 --all-textures  every texture of the project into the cache (web export)
//
// Loading, behaviours, HUD and rendering live in src/game/, shared with the
// agent tool (src/agent/). This file is only the program around them: the
// command line, the archive, the window and the log file.
//
// EVERY READ GOES THROUGH THE VFS. Not one fopen on a project path: in the
// export there is no project directory to open.

#include "game.hpp"
#include "runtime_script.hpp"
#include "wav_file.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

using daigame::log;

namespace {

// A game built with -mwindows has no console, and the first question when it
// does not start is "what did it say". So it always says it into a file next to
// the executable.
struct LogFile {
    FILE *file = nullptr;
    bool console = true;
};

void open_log(LogFile *out, const char *exe_path) {
    std::string path = exe_path && *exe_path ? exe_path : "daidalos_runtime";
    const size_t dot = path.find_last_of('.');
    const size_t slash = path.find_last_of("/\\");
    if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) path.resize(dot);
    path += ".log";
    out->file = std::fopen(path.c_str(), "wb");
#ifdef _WIN32
    out->console = GetConsoleWindow() != nullptr;
#endif
}

void write_log(void *user, const char *line) {
    LogFile *out = (LogFile *)user;
    if (out->console) { std::fputs(line, stdout); std::fputc('\n', stdout); std::fflush(stdout); }
    if (out->file) { std::fputs(line, out->file); std::fputc('\n', out->file); std::fflush(out->file); }
}

struct Arguments {
    const char *source = nullptr;       // a project dir or a .dpk
    const char *shot = nullptr;
    bool all_textures = false;      // headless: see daigame::prepare_all_textures
    const char *audio_dump = nullptr;   // how a build server hears a game
    const char *save_dir = nullptr;
    int headless_frames = 0;
    std::vector<KeyHold> holds;         // headless only
    const char *trace = nullptr;        // the node whose path is logged
    bool help = false;
};

Arguments parse_arguments(int argc, char **argv) {
    Arguments args;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : nullptr;
        if (a == "--headless") { args.headless_frames = next ? std::atoi(argv[++i]) : 120; }
        else if (a == "--shot") { args.shot = next; ++i; }
        else if (a == "--all-textures") args.all_textures = true;
        else if (a == "--audio-dump") { args.audio_dump = next; ++i; }
        else if (a == "--save-dir") { args.save_dir = next; ++i; }
        else if (a == "--trace") { args.trace = next; ++i; }
        else if (a == "--press") {
            if (!parse_hold(next, &args.holds)) log("--press wants <key>:<from>-<to>, got '%s'", next ? next : "");
            ++i;
        }
        else if (a == "--help" || a == "-h") args.help = true;
        else if (!args.source) args.source = argv[i];
    }
    if (args.headless_frames < 0) args.headless_frames = 0;
    return args;
}

bool mounted_archive(const char *path) {
    char err[512] = { 0 };
    if (dai_vfs_mount_archive(path, 0, err, sizeof(err)) != DAI_OK) return false;
    log("mounted: %s", dai_vfs_mount_name(0));
    return true;
}

// The export first (the archive is our own tail), then what was named, then a
// game.dpk lying beside the runtime. *project_dir is set for a folder run.
bool mount(const char *self, const char *source, std::string *project_dir) {
    char err[512] = { 0 };
    if (dai_vfs_mount_archive(nullptr, 0, err, sizeof(err)) == DAI_OK) {
        log("mounted: %s", dai_vfs_mount_name(0));
        return true;
    }
    if (self[0]) log("no archive in this executable (%s)", err);
    if (source) {
        if (dai_vfs_mount_dir(source, 0) == DAI_OK) {
            log("mounted: %s", dai_vfs_mount_name(0));
            *project_dir = source;
            return true;
        }
        if (mounted_archive(source)) return true;
        log("cannot mount '%s': %s", source, dai_vfs_last_error());
    }
    if (!self[0]) return false;
    const std::string exe = self;
    const size_t slash = exe.find_last_of('/');
    const std::string dir = slash == std::string::npos ? std::string() : exe.substr(0, slash);
    return mounted_archive((dir + "/game.dpk").c_str());
}

constexpr int TRACE_EVERY = 30;     // frames

void log_instances(int frame, float alpha, std::vector<dai_render_instance> *inst) {
    const uint32_t n = dai_scene_instances(daigame::scene(), inst->data(),
                                           (uint32_t)inst->size(), alpha);
    log("frame %d: tick %llu, %u instances", frame,
        (unsigned long long)dai_current_tick(daigame::world()), n);
    for (uint32_t i = 0; i < n && i < 16; ++i)
        log("   inst %u  pos %.3f %.3f %.3f", i, (double)(*inst)[i].position.x,
            (double)(*inst)[i].position.y, (double)(*inst)[i].position.z);
}

void write_shot(const char *path) {
    const daigame::Camera cam = daigame::game_camera();
    if (!daigame::render_frame(cam, 1.0f, true)) return;
    const size_t len = std::strlen(path);
    const dai_result wr = (len > 4 && std::strcmp(path + len - 4, ".png") == 0)
                              ? dai_render_write_png(daigame::renderer(), path)
                              : dai_render_write_ppm(daigame::renderer(), path);
    log("shot: %s -> %s", path, wr == DAI_OK ? "ok" : "FAILED");
}

// No window: mount, load, simulate, report. A real end to end test of
// everything except the pixels.
void run_headless(const Arguments &args) {
    const int tick_hz = daigame::boot().tick_hz > 0 ? daigame::boot().tick_hz : 60;
    const double dt = 1.0 / (double)tick_hz;
    const uint32_t mix_rate = 48000;
    const uint32_t mix_per_frame = mix_rate / (uint32_t)tick_hz;
    std::vector<float> mix;             // interleaved stereo
    std::vector<dai_render_instance> inst(4096);
    for (int f = 0; f < args.headless_frames; ++f) {
        apply_holds(args.holds, f);
        const float alpha = daigame::advance(dt);
        char line[128];
        if (args.trace && f % TRACE_EVERY == 0 && trace_line(args.trace, f, line, sizeof(line))) log("%s", line);
        if (args.audio_dump) {
            const size_t at = mix.size();
            mix.resize(at + (size_t)mix_per_frame * 2, 0.0f);
            if (!daigame::mix_audio(mix.data() + at, mix_per_frame)) mix.resize(at);
        }
        if (f == 0 || f == args.headless_frames - 1) log_instances(f, alpha, &inst);
    }
    const daigame::Camera cam = daigame::game_camera();
    log("camera: eye %.2f %.2f %.2f -> %.2f %.2f %.2f",
        (double)cam.eye.x, (double)cam.eye.y, (double)cam.eye.z,
        (double)cam.look.x, (double)cam.look.y, (double)cam.look.z);
    if (args.all_textures) daigame::prepare_all_textures();
    if (args.shot && daigame::renderer()) write_shot(args.shot);
    if (args.audio_dump && !mix.empty()) {
        const double peak = daigame::write_wav(args.audio_dump, mix, mix_rate);
        if (peak < 0) log("audio dump: cannot write %s", args.audio_dump);
        else log("audio dump: %s, %.2f s, peak %.3f", args.audio_dump,
                 (double)(mix.size() / 2) / (double)mix_rate, peak);
    }
    log("headless run finished after %d frames", args.headless_frames);
}

// DAI_PROFILE=1: average milliseconds per phase, every 60 frames.
void report_profile(int *frames, double frame_ms, double *worst) {
    if (frame_ms > *worst) *worst = frame_ms;
    if (++*frames < 60) return;
    daigame::PhaseTimes &t = daigame::phase_times();
    const double n = *frames;
    log("PROF max-frame-ms(cpu+render)=%.2f", *worst);
    log("PROF/frame ms: advance=%.3f scripts=%.3f sync=%.3f materials=%.3f "
        "lights=%.3f water=%.3f land=%.3f audio=%.3f render=%.3f", t.physics / n, t.scripts / n, t.sync / n,
        t.materials / n, t.lights / n, t.water / n, t.land / n, t.audio / n, t.render / n);
    t = daigame::PhaseTimes();
    *frames = 0;
    *worst = 0;
}

// Escape lets go of the mouse first and only quits when the pointer is already
// free; clicking back into the picture takes the mouse again.
bool handle_escape(dai_window *win, bool *was_down) {
    const bool down = dai_window_key_down(win, DAI_KEY_ESCAPE) != 0;
    if (down && !*was_down) {
        if (!dai_window_mouse_captured(win)) return false;
        dai_window_mouse_capture(win, 0);
    }
    *was_down = down;
    if (!dai_window_mouse_captured(win)) {
        uint32_t buttons = 0;
        dai_window_mouse(win, nullptr, nullptr, &buttons);
        if (buttons & (1u << 1)) dai_window_mouse_capture(win, 1);
    }
    return true;
}

// A game with a menu of its own (paused() in a behaviour) keeps the mouse while it is played. In the menu the
// pointer of the system is shown and free to leave the window: nothing in the game draws one. Whoever leaves the window
// while playing finds the menu open, and any click into the picture takes the mouse again. Only a mouse that was
// held can be lost: a window system without capture (the Wayland backend) would otherwise pause every game at once.
void keep_mouse(dai_window *win, bool *was_open) {
    static bool had_mouse = false;
    const bool open = daigame::in_menu(), resumed = *was_open && !open;
    *was_open = open;
    if (open) {
        dai_window_mouse_capture(win, 0);
        return;
    }
    if (dai_window_mouse_captured(win)) {
        had_mouse = true;
        return;
    }
    if (resumed) {
        dai_window_mouse_capture(win, 1);
        return;
    }
    if (had_mouse) daigame::ask_to_pause();
    uint32_t buttons = 0;
    dai_window_mouse(win, nullptr, nullptr, &buttons);
    if (buttons) dai_window_mouse_capture(win, 1);
}

dai_window *loading_window = nullptr;       // the hook below has no room for a pointer

// Drawn without a window too: a headless run then measures the same load (docs/STREAMING.md).
void show_loading(float share, float seconds) {
    if (loading_window) dai_window_poll(loading_window);
    dai_render_loading_picture(daigame::renderer(), share, seconds);
    if (loading_window) dai_window_present(loading_window);
}

// Opened as soon as there is a renderer, so that the load is seen. Null if it cannot be.
void open_window() {
    const dai_boot_config &boot = daigame::boot();
    char err[512] = { 0 };
    loading_window = dai_window_open(daigame::renderer(), boot.title, (uint32_t)boot.width, (uint32_t)boot.height,
                                     err, sizeof(err));
    if (!loading_window) { log("window failed: %s", err); return; }
    dai_render_realtime(daigame::renderer(), 1);
    if (boot.fullscreen) dai_window_fullscreen(loading_window, 1);
}

// The still picture behind a menu would come a thousand times a second and heat the card for nothing.
constexpr std::chrono::microseconds MENU_FRAME(1000000 / 120);

void run_window(dai_window *win, const char *trace) {
    dai_renderer *r = daigame::renderer();
    const bool profile = std::getenv("DAI_PROFILE") != nullptr;
    int profiled = 0;
    double worst = 0;
    bool escape_was_down = false, menu_was_open = false;
    int frame = 0;
    // A first person game owns the mouse: hidden, held in the middle and
    // reported as movement, or turning stops at the edge of the screen.
    dai_window_mouse_capture(win, 1);
    // The first picture builds the pipelines behind the loading picture: its time is not game time.
    daigame::render_frame(daigame::game_camera(), 1.0f, true);
    dai_window_present(win);
    auto last = std::chrono::high_resolution_clock::now();
    while (dai_window_poll(win)) {
        const auto now = std::chrono::high_resolution_clock::now();
        double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        if (dt > 0.25) dt = 0.25;          // a dragged window is not a jump
        if (daigame::has_menu()) keep_mouse(win, &menu_was_open);
        else if (!handle_escape(win, &escape_was_down)) break;
        if (daigame::quit_asked()) break;

        const float alpha = daigame::advance(dt);
        uint32_t width = dai_render_width(r), height = dai_render_height(r);
        dai_window_size(win, &width, &height);
        if (width && height && (width != dai_render_width(r) || height != dai_render_height(r)))
            dai_render_resize(r, width, height);
        daigame::render_frame(daigame::game_camera(), alpha, true);
        if (dai_render_lost(r)) break;      // a frozen window with sound helps nobody; the log says why
        dai_window_present(win);
        char line[128];
        if (trace && ++frame % TRACE_EVERY == 0 && trace_line(trace, frame, line, sizeof(line))) log("%s", line);
        if (daigame::shows_still()) std::this_thread::sleep_until(now + MENU_FRAME);
        if (profile)
            report_profile(&profiled, std::chrono::duration<double, std::milli>(
                               std::chrono::high_resolution_clock::now() - now).count(), &worst);
    }
}

int run(const Arguments &args, const char *self) {
    std::string project_dir;
    if (!mount(self, args.source, &project_dir)) {
        log("nothing to run: no archive appended, no project directory given.");
        log("usage: %s [project-dir | archive.dpk] [--headless <frames>]", self);
        return 1;
    }
    daigame::Options options;
    options.project_dir = project_dir;
    if (args.save_dir) options.save_dir = args.save_dir;
    const std::string exe = self;
    const size_t slash = exe.find_last_of("/\\");
    if (slash != std::string::npos) options.save_root = exe.substr(0, slash) + "/saves";
    // A screenshot needs a renderer but no window, which is what a machine with
    // a GPU and no display can do.
    options.render = !args.headless_frames || args.shot;
    options.load_audio = true;
    options.prepare_ahead = !args.headless_frames;
    options.on_loading = show_loading;
    if (!args.headless_frames) options.on_renderer = open_window;
    options.open_audio_device = !args.headless_frames;
    // A player gets a new run every time; a headless check the same one. A save
    // carries its seed, so either can be loaded again.
    if (!args.headless_frames) options.seed = (uint32_t)std::time(nullptr);

    std::string error;
    if (!daigame::start(options, &error)) { log("%s", error.c_str()); return 1; }
    dai_window *win = loading_window;
    if (!args.headless_frames) {
        if (!win) return 1;
        // Null in --headless: a game running with nobody at the controls.
        daigame::attach_window(win);
    }
    daigame::begin_play();
    if (win) run_window(win, args.trace);
    else run_headless(args);
    // The window goes first: stop() destroys the renderer it presents from.
    if (win) { daigame::attach_window(nullptr); dai_window_close(win); }
    daigame::stop();
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    char self[1024] = { 0 };
    dai_vfs_self_path(self, sizeof(self));
    LogFile log_file;
    open_log(&log_file, self);
    daigame::set_log_sink(write_log, &log_file);
    log("daidalos runtime %s", dai_version());
    if (self[0]) log("exe: %s", self);

    const Arguments args = parse_arguments(argc, argv);
    int code = 0;
    if (args.help)
        log("usage: %s [project-dir | archive.dpk] [--headless <frames>] [--shot <file.ppm>] "
            "[--audio-dump <file.wav>] [--save-dir <dir>] [--press <key>:<from>-<to>] [--trace <node>]", argv[0]);
    else
        code = run(args, self);
    dai_vfs_unmount_all();
    if (!code && !args.help) log("bye");
    if (log_file.file) std::fclose(log_file.file);
    return code;
}
