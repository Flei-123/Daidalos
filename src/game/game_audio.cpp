// The sound bank and the audio.* calls of behaviours. Events are recorded even
// without a mixer, so a test can tell "silent" from "never asked to play".
#include "game_state.hpp"

namespace daigame {
namespace {

double audio_play(const char *event, const double *pos, double volume, double pitch, void *) {
    State &g = state();
    if (!event || !*event) return 0;
    // Only replayable runs keep a history; a shipped game would grow it forever.
    if (g.options.deterministic)
        g.events.push_back(Event{ dai_current_tick(g.world), "audio", event, "",
                                  (float)(volume > 0 ? volume : 1.0) });
    if (!g.audio) return 0;
    dai_audio_event ev{};
    std::snprintf(ev.name, sizeof(ev.name), "%s", event);
    ev.volume = (float)(volume > 0 ? volume : 1.0);
    ev.pitch  = (float)(pitch  > 0 ? pitch  : 1.0);
    if (pos) {
        ev.is_3d = 1;
        ev.position = dai_vec3{ (float)pos[0], (float)pos[1], (float)pos[2] };
    }
    uint32_t voice = dai_audio_play_ex(g.audio, &ev, DAI_AUDIO_BUS_EVENT);
    // A parsed bank says nothing about sound coming out: a closed device or a
    // misspelled event looks identical otherwise. One line each, once.
    if (voice && !g.audio_reported_ok) {
        g.audio_reported_ok = true;
        log("audio: first event '%s' started (voice %u) - the mixer is running", event, voice);
    } else if (!voice && !g.audio_reported_bad) {
        g.audio_reported_bad = true;
        log("audio: event '%s' did NOT start - no voice. Wrong event name, "
            "no free voice, or the device never opened. THE GAME IS SILENT.", event);
    }
    return (double)voice;
}

// Aulos has no stop-by-handle yet; a one shot is over in under a second.
void audio_stop(double, void *) {}

void audio_listener(const double *pos, const double *fwd, void *) {
    if (!state().audio || !pos || !fwd) return;
    dai_audio_listener(state().audio,
                       dai_vec3{ (float)pos[0], (float)pos[1], (float)pos[2] },
                       dai_vec3{ (float)fwd[0], (float)fwd[1], (float)fwd[2] },
                       dai_vec3{ 0, 1, 0 }, dai_vec3{ 0, 0, 0 });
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

const dai_script_audio_host g_audio_host = { audio_play, audio_stop, audio_listener, nullptr };

}  // namespace

const dai_script_audio_host *audio_host() { return &g_audio_host; }

void open_audio() {
    State &g = state();
    if (!g.options.load_audio || !g.boot.audio_bank[0]) return;
    const int device = g.options.open_audio_device ? 1 : 0;
    const bool archived = g.options.project_dir.empty();
    const std::string bank = archived ? std::string(g.boot.audio_bank)
                                      : g.options.project_dir + "/" + g.boot.audio_bank;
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

void close_audio() {
    if (!state().audio) return;
    dai_audio_close(state().audio);
    state().audio = nullptr;
}

}  // namespace daigame
