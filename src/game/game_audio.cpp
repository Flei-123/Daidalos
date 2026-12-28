// The sound bank, the audio.* calls of behaviours and the music they steer.
// Events are recorded even without a mixer, so a test can tell "silent" from
// "never asked to play". Without a device the mixer is advanced tick by tick,
// so a headless run has the same music timeline as a played one.
#include "game_state.hpp"
#include "wav_file.hpp"

#include <fstream>

namespace daigame {
namespace {

constexpr uint32_t MIX_RATE = 48000;          // what dai_audio_open uses
constexpr float STOP_FADE_SECONDS = 0.05f;    // long enough to avoid a click
constexpr size_t MAX_CAPTURE_FRAMES = MIX_RATE * 600;
const char *const DEFAULT_BANK = "assets/audio/bank.json";

// One shots are skipped while a rewind fast forwards; music is a state and is
// steered all the way, or it would come out of the rewind at the wrong level.
bool sounds() {
    const State &g = state();
    return g.audio && g.feel.sound && !g.run.replaying;
}

bool has_music() { return state().audio && state().feel.sound; }

void record(const char *kind, const std::string &name, const std::string &detail, double value) {
    State &g = state();
    if (g.options.record_events)
        g.events.push_back(Event{ run_tick(), kind, name, detail, (float)value });
}

// A parsed bank says nothing about sound coming out: a closed device or a misspelled event looks
// identical otherwise. One line each, once.
void report_start(const char *event, uint32_t voice) {
    State &g = state();
    if (voice) {
        if (!g.audio_reported_ok) log("audio: first event '%s' started (voice %u) - the mixer is running", event, voice);
        g.audio_reported_ok = true;
        return;
    }
    if (!g.audio_reported_bad.insert(event).second) return;
    if (dai_audio_event_exists(g.audio, event)) log("audio: event '%s' did not start: no free voice, or the device never opened", event);
    else log("audio: the bank has no event '%s'", event);
}

double audio_play(const char *event, const double *pos, double volume, double pitch, void *) {
    State &g = state();
    if (!event || !*event) return 0;
    // "@key": the string table of the language names the sound, so a spoken line has one per tongue.
    char named[sizeof(dai_audio_event::name)] = { 0 };
    if (*event == '@') event = dai_strings_resolve(g.strings, event, named, sizeof(named));
    record("audio", event, "", volume > 0 ? volume : 1.0);
    if (!sounds()) return 0;
    dai_audio_event ev{};
    std::snprintf(ev.name, sizeof(ev.name), "%s", event);
    ev.volume = (float)(volume > 0 ? volume : 1.0);
    ev.pitch  = (float)(pitch  > 0 ? pitch  : 1.0);
    if (pos) {
        ev.is_3d = 1;
        ev.position = dai_vec3{ (float)pos[0], (float)pos[1], (float)pos[2] };
    }
    const uint32_t voice = dai_audio_play_ex(g.audio, &ev, DAI_AUDIO_BUS_EVENT);
    report_start(event, voice);
    return (double)voice;
}

void audio_stop(double handle, void *) {
    if (state().audio && handle > 0) dai_audio_stop(state().audio, (uint32_t)handle, STOP_FADE_SECONDS);
}

void audio_listener(const double *pos, const double *fwd, void *) {
    if (!state().audio || !pos || !fwd) return;
    dai_audio_listener(state().audio,
                       dai_vec3{ (float)pos[0], (float)pos[1], (float)pos[2] },
                       dai_vec3{ (float)fwd[0], (float)fwd[1], (float)fwd[2] },
                       dai_vec3{ 0, 1, 0 }, dai_vec3{ 0, 0, 0 });
}

double audio_music(const char *name, double intensity, void *) {
    State &g = state();
    record("music", name, "start", intensity);
    if (!has_music()) return 0;
    if (!dai_audio_music_start(g.audio, name, (float)intensity)) {
        log("audio: music '%s' did not start - no such set in the bank", name);
        return 0;
    }
    g.music_name = name;
    return 1;
}

void audio_intensity(double value, void *) {
    if (has_music()) dai_audio_music_intensity(state().audio, (float)value);
}

double audio_stinger(const char *name, void *) {
    record("music", name, "stinger", 1.0);
    return sounds() ? dai_audio_music_stinger(state().audio, name) : 0;
}

void audio_music_stop(double fade_seconds, void *) {
    record("music", state().music_name, "stop", fade_seconds);
    if (has_music()) dai_audio_music_stop(state().audio, (float)fade_seconds);
}

// Aulos asks for a path, the VFS hands over the bytes (compressed entries are
// really read and allocated, hence the matching release).
int audio_vfs_read(const char *path, void **out, size_t *len, void *) {
    if (!path || !out || !len) return 0;
    size_t n = 0;
    void *bytes = dai_vfs_read(path, &n);
    if (!bytes) return 0;
    *out = bytes;
    *len = n;
    return 1;
}

void audio_vfs_release(void *bytes, void *) { if (bytes) dai_vfs_free(bytes); }

const dai_script_audio_host g_audio_host = { audio_play, audio_stop, audio_listener, nullptr,
                                             audio_music, audio_intensity, audio_stinger,
                                             audio_music_stop };

// The boot config's bank, else the one sound.build writes into the project.
std::string bank_of_project(bool archived) {
    const State &g = state();
    if (g.boot.audio_bank[0]) return g.boot.audio_bank;
    const bool there = archived ? dai_vfs_exists(DEFAULT_BANK) != 0
                                : !written_bank(g.options.project_dir).empty();
    return there ? DEFAULT_BANK : "";
}

// Without a device nobody pulls the mixer: do it here, so voices end, music
// moves on and a capture gets the samples.
void mix_tick(double dt) {
    State &g = state();
    g.audio_frames_due += dt * MIX_RATE;
    const uint32_t frames = (uint32_t)g.audio_frames_due;
    g.audio_frames_due -= frames;
    std::vector<float> block((size_t)frames * 2);
    mix_audio(block.data(), frames);
    if (g.capturing && g.capture.size() < MAX_CAPTURE_FRAMES * 2)
        g.capture.insert(g.capture.end(), block.begin(), block.end());
}

void record_music_changes() {
    dai_audio_music_change change;
    while (dai_audio_music_poll(state().audio, &change)) {
        std::string layers;
        for (uint32_t i = 0; i < 8; ++i)
            if (change.layers >> i & 1u) layers += (layers.empty() ? "" : "+") + std::to_string(i);
        record("music", state().music_name,
               "bar " + std::to_string(change.bar) + " layers " + (layers.empty() ? "none" : layers),
               change.intensity);
    }
}

}  // namespace

std::string written_bank(const std::string &project) {
    return std::ifstream(project + "/" + DEFAULT_BANK).good() ? DEFAULT_BANK : "";
}

const dai_script_audio_host *audio_host() { return &g_audio_host; }

void play_at(const char *event, const double *pos, double volume, double pitch) {
    audio_play(event, pos, volume, pitch, nullptr);
}

void open_audio() {
    State &g = state();
    if (!g.options.load_audio) return;
    const bool archived = g.options.project_dir.empty();
    const std::string name = bank_of_project(archived);
    if (name.empty()) return;
    const int device = g.options.open_audio_device ? 1 : 0;
    const std::string bank = archived ? name : g.options.project_dir + "/" + name;
    const std::string root = bank.substr(0, bank.find_last_of('/') + 1);
    char err[256] = { 0 };
    // Exported game: bank and samples live in the archive appended to the
    // executable, so the mixer gets a reader instead of a folder.
    g.audio = archived
        ? dai_audio_open_reader(bank.c_str(), root.c_str(), device,
                                audio_vfs_read, audio_vfs_release, nullptr, err, sizeof(err))
        : dai_audio_open(bank.c_str(), root.c_str(), device, err, sizeof(err));
    if (!g.audio) log("audio: %s (the game runs silent)", err);
    else if (archived) log("audio: bank '%s' out of the archive", bank.c_str());
    else log("audio: bank '%s', samples from '%s'", bank.c_str(), root.c_str());
}

void update_audio(double dt) {
    State &g = state();
    if (!g.audio) return;
    dai_audio_update(g.audio);
    if (!g.options.open_audio_device && !g.run.replaying) mix_tick(dt);
    record_music_changes();
}

// "Play on start" audio sources: the name of a music set starts the music at
// intensity 0, any other name is an ordinary event.
void start_scene_audio() {
    State &g = state();
    if (!g.audio || !g.doc) return;
    std::vector<dai_node> nodes(dai_doc_count(g.doc));
    if (!nodes.empty()) dai_doc_nodes(g.doc, nodes.data(), (uint32_t)nodes.size());
    for (dai_node node : nodes) {
        dai_node_desc desc;
        if (dai_doc_get(g.doc, node, &desc) != DAI_OK || !desc.audio_autoplay || !desc.audio_event[0]) continue;
        if (dai_audio_music_exists(g.audio, desc.audio_event)) audio_music(desc.audio_event, 0.0, nullptr);
        else audio_play(desc.audio_event, nullptr, desc.audio_volume, 1.0, nullptr);
    }
}

void silence_audio() {
    State &g = state();
    if (!g.audio) return;
    dai_audio_stop_all(g.audio);
    g.music_name.clear();
}

bool capture_audio(const std::string &path) {
    State &g = state();
    if (path.empty()) {
        g.capturing = g.audio != nullptr;
        g.capture.clear();
        return g.capturing;
    }
    const bool written = !g.capture.empty() && write_wav(path.c_str(), g.capture, MIX_RATE) >= 0;
    g.capturing = false;
    g.capture.clear();
    return written;
}

void close_audio() {
    if (!state().audio) return;
    dai_audio_close(state().audio);
    state().audio = nullptr;
}

}  // namespace daigame
