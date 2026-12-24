#include "audio_mix.hpp"

#include "dai_audio.h"
#include "temp_file.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace daifilm {
namespace {

const uint32_t BLOCK = 512;                 // frames mixed at a time
const float SILENT_BUS = -1;                // an invalid bus: the event keeps its own

struct Close {
    void operator()(dai_audio_backend *b) const { dai_audio_close(b); }
};
typedef std::unique_ptr<dai_audio_backend, Close> Mixer;

size_t sample_of(double seconds) { return (size_t)(std::max(0.0, seconds) * MIX_RATE + 0.5); }

std::string json_path(const std::string &path) {
    std::string out;
    for (char c : path) {
        if (c == '"') out += '\\';
        out += c == '\\' ? '/' : c;     // Windows reads forward slashes too
    }
    return out;
}

std::string absolute(const std::string &project, const std::string &file) {
    const bool rooted = !file.empty() && (file[0] == '/' || file[0] == '\\' || (file.size() > 1 && file[1] == ':'));
    return rooted ? file : project + "/" + file;
}

Mixer open_bank(const std::string &bank, const std::string &root, std::string *error) {
    char why[256] = { 0 };
    Mixer mixer(dai_audio_open(bank.c_str(), root.c_str(), 0, why, sizeof(why)));
    if (!mixer) *error = std::string("audio: ") + why;
    return mixer;
}

// One block at `at`, added to the film's track.
void add_block(dai_audio_backend *mixer, std::vector<float> &film, size_t at, uint32_t frames, float level) {
    float block[BLOCK * 2];
    if (!dai_audio_render(mixer, block, frames)) return;
    for (uint32_t i = 0; i < frames * 2 && at * 2 + i < film.size(); ++i) film[at * 2 + i] += block[i] * level;
}

float fade_level(const Music &music, double since, double left) {
    double level = 1;
    if (music.fade_in > 0) level = std::min(level, since / music.fade_in);
    if (music.fade_out > 0) level = std::min(level, left / music.fade_out);
    return (float)std::max(0.0, std::min(1.0, level));
}

// A music file is played as the only event of a bank written for it.
bool add_music(const Music &music, const std::string &project, Mix *mix, std::string *error) {
    const std::string file = absolute(project, music.file);
    if (FILE *f = std::fopen(file.c_str(), "rb")) std::fclose(f);
    else { *error = "music: no file " + file; return false; }
    TempFile bank("film-music.json");
    if (!bank.write("{\"events\":[{\"name\":\"film.music\",\"bus\":\"music\",\"sample\":\"" + json_path(file) + "\"}]}")) {
        *error = "music: cannot write a temporary file";
        return false;
    }
    Mixer mixer = open_bank(bank.path(), "", error);
    if (!mixer) return false;
    dai_audio_event event{};
    std::snprintf(event.name, sizeof(event.name), "film.music");
    event.volume = music.volume;
    if (!dai_audio_play_ex(mixer.get(), &event, DAI_AUDIO_BUS_MUSIC)) {
        *error = "music: cannot play " + file;
        return false;
    }
    float skipped[BLOCK * 2];
    for (size_t left = sample_of(music.offset); left; ) {
        const uint32_t frames = (uint32_t)std::min<size_t>(left, BLOCK);
        dai_audio_render(mixer.get(), skipped, frames);
        left -= frames;
    }
    const size_t total = mix->stereo.size() / 2;
    for (size_t at = sample_of(music.at); at < total; at += BLOCK) {
        const double seconds = at / (double)MIX_RATE;
        const uint32_t frames = (uint32_t)std::min<size_t>(BLOCK, total - at);
        add_block(mixer.get(), mix->stereo, at, frames,
                  fade_level(music, seconds - music.at, total / (double)MIX_RATE - seconds));
        // asked after mixing: a voice only counts once the mixer has started it
        if (!dai_audio_voices(mixer.get())) {
            mix->music_end = std::max(mix->music_end, (at + frames) / (double)MIX_RATE);
            return true;
        }
    }
    return true;
}

// Events of the bank, each started at its exact sample.
bool add_sounds(const Film &film, const std::string &bank, Mix *mix, std::string *error) {
    if (bank.empty()) {
        *error = "the film plays sounds but names no 'bank' and the project has none";
        return false;
    }
    const size_t slash = bank.find_last_of('/');
    Mixer mixer = open_bank(bank, slash == std::string::npos ? "." : bank.substr(0, slash), error);
    if (!mixer) return false;
    const size_t total = mix->stereo.size() / 2;
    size_t next = 0;
    for (size_t at = 0; at < total; ) {
        for (; next < film.sounds.size() && sample_of(film.sounds[next].time) <= at; ++next) {
            const Sound &sound = film.sounds[next];
            dai_audio_event event{};
            std::snprintf(event.name, sizeof(event.name), "%s", sound.event.c_str());
            event.volume = sound.volume;
            event.pitch = sound.pitch;
            if (!dai_audio_play_ex(mixer.get(), &event, (int)SILENT_BUS)) {
                *error = "line " + std::to_string(sound.line) + ": the bank has no event '" + sound.event + "'";
                return false;
            }
        }
        size_t end = std::min(total, at + BLOCK);
        if (next < film.sounds.size()) end = std::min(end, std::max(at + 1, sample_of(film.sounds[next].time)));
        add_block(mixer.get(), mix->stereo, at, (uint32_t)(end - at), 1.0f);
        at = end;
    }
    return true;
}

}  // namespace

bool mix_film(const Film &film, const std::string &project, const std::string &bank, Mix *out, std::string *error) {
    *out = Mix{};
    if (film.music.empty() && film.sounds.empty()) return true;
    // exactly as long as the pictures
    out->stereo.assign((size_t)((uint64_t)film.pictures() * MIX_RATE / film.fps) * 2, 0.0f);
    for (const Music &music : film.music)
        if (!add_music(music, project, out, error)) return false;
    return film.sounds.empty() || add_sounds(film, bank, out, error);
}

}  // namespace daifilm
