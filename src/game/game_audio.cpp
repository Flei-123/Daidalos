// The sound bank and the mixer's life. Without a device the mixer is advanced tick by tick,
// so a headless run has the same music timeline as a played one.
#include "game_state.hpp"
#include "wav_file.hpp"

#include "dai_audio_control.h"

#include <fstream>

namespace daigame {
namespace {

constexpr uint32_t MIX_RATE = 48000;          // what dai_audio_open uses
constexpr float MUSIC_IN_MENU = 0.5f;         // of its volume while the game is paused
constexpr size_t MAX_CAPTURE_FRAMES = MIX_RATE * 600;
const char *const DEFAULT_BANK = "assets/audio/bank.json";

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

// Everything that sounds stands still with the world, but for the music. What the menu starts
// afterwards is heard. By the edge, so that a scene left in the middle of a pause ends it as well.
void follow_pause() {
    State &g = state();
    if (g.audio_paused == g.run.paused) return;
    const float music = dai_audio_bus_get(g.audio, DAI_AUDIO_BUS_MUSIC) / music_share();
    g.audio_paused = g.run.paused;
    dai_audio_pause_voices(g.audio, g.audio_paused ? 1 : 0, "music");
    dai_audio_bus_set(g.audio, DAI_AUDIO_BUS_MUSIC, music * music_share());
}

}  // namespace

float music_share() { return state().audio_paused ? MUSIC_IN_MENU : 1.0f; }

std::string written_bank(const std::string &project) {
    return std::ifstream(project + "/" + DEFAULT_BANK).good() ? DEFAULT_BANK : "";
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
    follow_pause();
    if (!g.run.replaying) update_sound_scene(dt);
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
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->audio_autoplay || !record->audio_event[0]) continue;
        const dai_node_desc &desc = *record;
        if (dai_audio_music_exists(g.audio, desc.audio_event)) start_music(desc.audio_event, 0.0);
        else play_at(desc.audio_event, nullptr, desc.audio_volume, 1.0);
    }
}

void silence_audio() {
    State &g = state();
    if (!g.audio) return;
    dai_audio_stop_all(g.audio);
    clear_sound_scene();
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

dai_audio_backend *audio_backend() { return state().audio; }

void close_audio() {
    if (!state().audio) return;
    dai_audio_close(state().audio);
    state().audio = nullptr;
    state().audio_paused = false;
}

}  // namespace daigame
