#include "audio_mix.hpp"

#include "paths.hpp"

#include "dai_audio_control.h"
#include "temp_file.hpp"
#include "voice_level.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>

namespace daifilm {
namespace {

const uint32_t BLOCK = 512;                 // frames mixed at a time
const float SPEAKS = 0.006f;                // louder than the breath between two words
// Seconds: the music is down when the first word comes, waits through a pause and comes back slowly.
const double DUCKS_WITHIN = 0.25, WAITS = 0.45, RETURNS_WITHIN = 0.8;
const float SILENT_BUS = -1;                // an invalid bus: the event keeps its own
const float CEILING_DB = -1;                // of the peaks: a codec may put a little on top of them
const float MOST_LOUDER_DB = 12;            // a film of one drop does not become a bang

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

// 0..1 per block of a track that holds the voices alone: how far the music has stepped back.
std::vector<float> speaking(const std::vector<float> &voices) {
    const long blocks = (long)(voices.size() / (BLOCK * 2)) + 1;
    const double block = BLOCK / (double)MIX_RATE;
    std::vector<char> loud((size_t)blocks);
    for (size_t i = 0; i < voices.size(); ++i)
        if (std::fabs(voices[i]) > SPEAKS) loud[i / (BLOCK * 2)] = 1;
    std::vector<float> out((size_t)blocks);
    double level = 0;
    long last = -blocks, next = 0;
    for (long b = 0; b < blocks; ++b) {
        if (loud[(size_t)b]) last = b;
        for (next = std::max(next, b); next < blocks && !loud[(size_t)next]; ) ++next;
        const bool down = (next < blocks && (next - b) * block <= DUCKS_WITHIN) || (b - last) * block <= WAITS;
        level += down ? block / DUCKS_WITHIN : -block / RETURNS_WITHIN;
        out[(size_t)b] = (float)(level = std::min(1.0, std::max(0.0, level)));
    }
    return out;
}

typedef std::function<float(double)> Loudness;      // at a second of the film

// A file is played as the only event of a bank written for it. `ended`: the second it ran out.
bool add_file(const Music &music, const char *kind, const std::string &project, const Loudness &loudness, Mix *mix,
              double *ended, std::string *error) {
    const std::string file = in_project(project, music.file);
    if (FILE *f = std::fopen(file.c_str(), "rb")) std::fclose(f);
    else { *error = std::string(kind) + ": no file " + file; return false; }
    TempFile bank("film-music.json");
    if (!bank.write("{\"events\":[{\"name\":\"film.music\",\"bus\":\"music\",\"sample\":\"" + json_path(file) + "\"}]}")) {
        *error = std::string(kind) + ": cannot write a temporary file";
        return false;
    }
    Mixer mixer = open_bank(bank.path(), "", error);
    if (!mixer) return false;
    dai_audio_event event{};
    std::snprintf(event.name, sizeof(event.name), "film.music");
    event.volume = music.volume;
    if (!dai_audio_play_ex(mixer.get(), &event, DAI_AUDIO_BUS_MUSIC)) {
        *error = std::string(kind) + ": cannot play " + file;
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
        const uint32_t frames = (uint32_t)std::min<size_t>(BLOCK, total - at);
        add_block(mixer.get(), mix->stereo, at, frames, loudness(at / (double)MIX_RATE));
        // asked after mixing: a voice only counts once the mixer has started it
        if (!dai_audio_voices(mixer.get())) {
            *ended = (at + frames) / (double)MIX_RATE;
            return true;
        }
    }
    return true;
}

bool add_voices(const Film &film, const std::string &project, Mix *mix, std::string *error) {
    double ignored = 0;
    for (const Speech &line : film.speeches) {
        if (line.voice.empty()) continue;
        Music voice;
        voice.file = line.voice;
        voice.at = line.start;
        voice.volume = line.volume;
        if (!add_file(voice, "voice", project, [](double) { return 1.0f; }, mix, &ignored, error)) {
            *error = "line " + std::to_string(line.line) + ": " + *error;
            return false;
        }
    }
    return true;
}

// Mixed after the voices, before anything else: it listens to what is there.
bool add_music(const Film &film, const std::string &project, Mix *mix, std::string *error) {
    const std::vector<float> spoken = speaking(mix->stereo);
    const double length = mix->stereo.size() / 2 / (double)MIX_RATE;
    for (const Music &music : film.music) {
        const auto loudness = [&](double seconds) {
            const float back = spoken[std::min(spoken.size() - 1, (size_t)(seconds * MIX_RATE / BLOCK))];
            return fade_level(music, seconds - music.at, length - seconds) * (1 - (1 - music.duck) * back);
        };
        double ended = -1;
        if (!add_file(music, "music", project, loudness, mix, &ended, error)) return false;
        mix->music_end = std::max(mix->music_end, ended);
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
            if (!dai_audio_play_ex(mixer.get(), &event, (int)SILENT_BUS) && !sound.optional) {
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
    const bool spoken = std::any_of(film.speeches.begin(), film.speeches.end(),
                                    [](const Speech &line) { return !line.voice.empty(); });
    if (film.music.empty() && film.sounds.empty() && !spoken) return true;
    // exactly as long as the pictures
    out->stereo.assign((size_t)((uint64_t)film.pictures() * MIX_RATE / film.fps) * 2, 0.0f);
    if (!add_voices(film, project, out, error)) return false;
    const std::vector<float> voices = spoken ? out->stereo : std::vector<float>();
    if (!add_music(film, project, out, error)) return false;
    if (!film.sounds.empty() && !add_sounds(film, bank, out, error)) return false;
    out->over_rest = stand_out(film, voices, out->stereo, MIX_RATE);
    out->lufs = dai_audio_master(out->stereo.data(), (uint32_t)(out->stereo.size() / 2), (float)film.loudness,
                                 CEILING_DB, MOST_LOUDER_DB);
    return true;
}

}  // namespace daifilm
