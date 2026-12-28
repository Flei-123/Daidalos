// Daidalos - the synthesizer behind dai_audio_voice.h.
#include "dai_audio_voice.h"

#include "dai_audio_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#ifndef DAI_NO_AUDIO
extern "C" {
#include "aulos_voice.h"
}

struct dai_speech {
    aul_speech data{};
};

namespace {

dai_speech_word word_of(const aul_speech_mark *marks, uint32_t count, uint32_t index) {
    if (index >= count) return { 0.0f, 0.0f, "" };
    return { marks[index].start, marks[index].end, marks[index].text };
}

void put_le(std::FILE *f, uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) std::fputc((int)((value >> (8 * i)) & 0xFF), f);
}

}  // namespace

extern "C" {

dai_speech *dai_speech_render(const char *request_json, char *err, size_t err_len) {
    dai_speech *speech = new dai_speech();
    if (request_json && aul_speak(request_json, &speech->data, err, err_len) == AUL_OK) return speech;
    delete speech;
    return nullptr;
}

void dai_speech_free(dai_speech *speech) {
    if (!speech) return;
    aul_speech_free(&speech->data);
    delete speech;
}

float dai_speech_seconds(const dai_speech *s) {
    return s && s->data.sample_rate ? (float)s->data.frames / (float)s->data.sample_rate : 0.0f;
}

uint32_t dai_speech_word_count(const dai_speech *s) { return s ? s->data.word_count : 0; }
uint32_t dai_speech_phone_count(const dai_speech *s) { return s ? s->data.phone_count : 0; }

dai_speech_word dai_speech_word_at(const dai_speech *s, uint32_t index) {
    return word_of(s ? s->data.words : nullptr, dai_speech_word_count(s), index);
}

dai_speech_word dai_speech_phone_at(const dai_speech *s, uint32_t index) {
    return word_of(s ? s->data.phones : nullptr, dai_speech_phone_count(s), index);
}

uint32_t dai_speech_mouth(const dai_speech *s, const float **values, uint32_t *rate) {
    if (values) *values = s ? s->data.mouth : nullptr;
    if (rate) *rate = s ? s->data.mouth_rate : 0;
    return s ? s->data.mouth_count : 0;
}

int dai_speech_save(const dai_speech *s, const char *wav_path) {
    std::FILE *f = s && wav_path ? std::fopen(wav_path, "wb") : nullptr;
    if (!f) return 0;
    const uint32_t bytes = s->data.frames * 2, rate = s->data.sample_rate;
    std::fputs("RIFF", f);
    put_le(f, 36 + bytes, 4);
    std::fputs("WAVEfmt ", f);
    put_le(f, 16, 4); put_le(f, 1, 2); put_le(f, 1, 2);      // PCM, mono
    put_le(f, rate, 4); put_le(f, rate * 2, 4);
    put_le(f, 2, 2); put_le(f, 16, 2);
    std::fputs("data", f);
    put_le(f, bytes, 4);
    for (uint32_t i = 0; i < s->data.frames; ++i) {
        const float v = std::max(-1.0f, std::min(1.0f, s->data.samples[i]));
        put_le(f, (uint32_t)(int32_t)std::lround(v * 32767.0f), 2);
    }
    return std::fclose(f) == 0 ? 1 : 0;
}

int dai_audio_add_speech(dai_audio_backend *b, const char *name, const dai_speech *s, const char *bus) {
    if (!b || !name || !s) return 0;
    return aul_add_sound(b->sys, name, s->data.samples, s->data.frames, s->data.sample_rate, bus) == AUL_OK;
}

}  // extern "C"

#else  // DAI_NO_AUDIO

extern "C" {
dai_speech *dai_speech_render(const char *, char *err, size_t err_len) {
    if (err && err_len) std::snprintf(err, err_len, "built without audio (DAI_NO_AUDIO)");
    return nullptr;
}
void dai_speech_free(dai_speech *) {}
float dai_speech_seconds(const dai_speech *) { return 0.0f; }
uint32_t dai_speech_word_count(const dai_speech *) { return 0; }
uint32_t dai_speech_phone_count(const dai_speech *) { return 0; }
dai_speech_word dai_speech_word_at(const dai_speech *, uint32_t) { return { 0.0f, 0.0f, "" }; }
dai_speech_word dai_speech_phone_at(const dai_speech *, uint32_t) { return { 0.0f, 0.0f, "" }; }
uint32_t dai_speech_mouth(const dai_speech *, const float **, uint32_t *) { return 0; }
int dai_speech_save(const dai_speech *, const char *) { return 0; }
int dai_audio_add_speech(dai_audio_backend *, const char *, const dai_speech *, const char *) { return 0; }
}

#endif
