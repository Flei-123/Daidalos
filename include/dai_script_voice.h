/* Speech and song from a behaviour, as the global `voice`. Included by
 * dai_script.h. A spoken line starts like any event: audio.stop, audio.volume
 * and audio.follow work on the handle.
 *
 *   voice.say(text[, {voice, lang, ...audio.play options}])   -> handle
 *   voice.sing([[pitch, beats, syllable], ...][, {tempo, voice, lang, ...}])
 *   voice.info(handle) -> {seconds, words: [{start, end, text}], mouth, mouthRate}
 *
 * "@key" texts come from the string table; lang defaults to the game's. A text
 * that cannot be spoken is a script error. */
#ifndef DAI_SCRIPT_VOICE_H
#define DAI_SCRIPT_VOICE_H

#include "dai_audio_voice.h"
#include "dai_script_audio.h"

/* A spoken line as plain data: the script layer links without the synthesizer. */
typedef struct dai_script_line {
    float                  seconds;
    const dai_speech_word *words;
    uint32_t               word_count;
    const float           *mouth;        /* 0..1, mouth_rate values per second */
    uint32_t               mouth_count, mouth_rate;
} dai_script_line;

typedef struct dai_script_voice_host {
    /* the words behind "@key" (or text itself), valid while buf is */
    const char *(*text)(const char *text, char *buf, size_t n, void *user);
    const char *(*language)(void *user);                   /* "de" or "en" */
    /* 0 = nothing played; error is filled when the request itself is wrong */
    double (*speak)(const char *request_json, const dai_script_sound *sound,
                    char *error, size_t error_len, void *user);
    int (*line)(double handle, dai_script_line *out, void *user);    /* 0 = unknown */
    void *user;
} dai_script_voice_host;

#endif /* DAI_SCRIPT_VOICE_H */
