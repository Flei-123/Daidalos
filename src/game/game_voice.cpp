// The `voice.*` calls of behaviours: render once, then start like any event.
#include "game_state.hpp"

#include <cstdio>
#include <cstring>

namespace daigame {
namespace {

constexpr size_t REMEMBERED_STARTS = 64;       // handles voice.info can still answer
constexpr const char *SPEECH_BUS = "sfx";

const char *host_text(const char *text, char *buf, size_t n, void *) {
    return *text == '@' ? dai_strings_resolve(state().strings, text, buf, n) : text;
}

const char *host_language(void *) {
    const dai_strings *strings = state().strings;
    const char *lang = strings ? dai_strings_lang(strings) : nullptr;
    return lang && !std::strncmp(lang, "de", 2) ? "de" : "en";
}

const VoiceLine *line_for(const char *request, char *error, size_t error_len) {
    VoiceLines &lines = state().voices;
    const auto known = lines.by_request.find(request);
    if (known != lines.by_request.end()) return &known->second;
    dai_speech *speech = dai_speech_render(request, error, error_len);
    if (!speech) return nullptr;
    VoiceLine &line = lines.by_request[request];
    line.event = "voice#" + std::to_string(lines.by_request.size());
    line.speech.reset(speech);
    for (uint32_t i = 0; i < dai_speech_word_count(speech); ++i)
        line.words.push_back(dai_speech_word_at(speech, i));
    return &line;
}

double host_speak(const char *request, const dai_script_sound *sound, char *error, size_t error_len, void *) {
    const VoiceLine *line = line_for(request, error, error_len);
    if (!line) return 0;
    record_sound_event("voice", line->event, request, sound->volume);
    dai_audio_backend *audio = state().audio;
    if (!audio || !dai_audio_add_speech(audio, line->event.c_str(), line->speech.get(), SPEECH_BUS)) return 0;
    const double handle = play_sound(line->event.c_str(), *sound);
    std::vector<std::pair<double, const VoiceLine *>> &started = state().voices.started;
    if (started.size() >= REMEMBERED_STARTS) started.erase(started.begin());
    if (handle > 0) started.emplace_back(handle, line);
    return handle;
}

int host_line(double handle, dai_script_line *out, void *) {
    for (const auto &start : state().voices.started) {
        if (start.first != handle) continue;
        const VoiceLine &line = *start.second;
        out->seconds = dai_speech_seconds(line.speech.get());
        out->words = line.words.data();
        out->word_count = (uint32_t)line.words.size();
        out->mouth_count = dai_speech_mouth(line.speech.get(), &out->mouth, &out->mouth_rate);
        return 1;
    }
    return 0;
}

const dai_script_voice_host g_voice_host = { host_text, host_language, host_speak, host_line, nullptr };

}  // namespace

const dai_script_voice_host *voice_host() { return &g_voice_host; }

}  // namespace daigame
