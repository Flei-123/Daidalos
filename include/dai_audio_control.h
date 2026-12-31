/* Daidalos - control of running sounds, named buses and mix states, and what
 * the mixer is doing. The bank format is Aulos' own (aulos/README.md).
 * Like dai_audio.h: no-ops on a NULL backend and in DAI_NO_AUDIO builds. */
#ifndef DAI_AUDIO_CONTROL_H
#define DAI_AUDIO_CONTROL_H

#include "dai_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What one start asks for on top of the bank. All optional. */
typedef struct dai_audio_play_options {
    const char *bus;           /* NULL: the event's own                 */
    const char *switch_group;  /* case of a switch event for this start */
    const char *switch_value;
    float       occlusion;     /* 0 open .. 1 behind a wall             */
} dai_audio_play_options;

/* Like dai_audio_play_ex. The handle stands for every voice of the event. */
DAI_API uint32_t dai_audio_play_sound(dai_audio_backend *b, const dai_audio_event *ev,
                                      const dai_audio_play_options *options);

DAI_API int  dai_audio_playing(dai_audio_backend *b, uint32_t instance);
DAI_API void dai_audio_volume(dai_audio_backend *b, uint32_t instance, float volume);
DAI_API void dai_audio_pitch(dai_audio_backend *b, uint32_t instance, float pitch);
/* 0 when the event declares no parameter of that name. */
DAI_API int  dai_audio_param(dai_audio_backend *b, uint32_t instance, const char *name, float value);
DAI_API void dai_audio_occlusion(dai_audio_backend *b, uint32_t instance, float amount);
/* Every voice that plays now stands still until paused 0, but for those on
 * except_bus (may be NULL) and music sets. What starts in between is heard. */
DAI_API void dai_audio_pause_voices(dai_audio_backend *b, int paused, const char *except_bus);
DAI_API void dai_audio_switch(dai_audio_backend *b, const char *group, const char *value);
/* fade_seconds < 0: the bank's own time. 0 = the bank has no such state. */
DAI_API int  dai_audio_state(dai_audio_backend *b, const char *name, int active, float fade_seconds);

/* Buses by name; the four fixed ones of dai_audio.h are among them. All
 * return 0 when the bus (or effect, or parameter) does not exist. */
DAI_API int dai_audio_bus_create(dai_audio_backend *b, const char *bus, const char *parent);
DAI_API int dai_audio_bus_volume(dai_audio_backend *b, const char *bus, float volume);
DAI_API int dai_audio_bus_silence(dai_audio_backend *b, const char *bus, int muted);
/* JSON array, see aulos.h; "[]" removes the chain. */
DAI_API int dai_audio_bus_effects(dai_audio_backend *b, const char *bus, const char *effects_json);
DAI_API int dai_audio_bus_send(dai_audio_backend *b, const char *bus, const char *to, float level);
DAI_API int dai_audio_bus_param(dai_audio_backend *b, const char *bus, int effect,
                                const char *param, float value);

typedef struct dai_audio_voice_info {
    uint32_t instance;
    char     event[64];
    char     bus[32];
    float    volume, pitch, lowpass_hz, occlusion;
    int      delayed, spatial;
} dai_audio_voice_info;

typedef struct dai_audio_rejection {
    double      seconds;       /* mixed time of the refusal             */
    char        event[64];
    const char *reason;        /* "cooldown", "unknown_event", ...      */
} dai_audio_rejection;

/* Fill at most max entries and return how many, rejections oldest first. */
DAI_API uint32_t dai_audio_voice_list(dai_audio_backend *b, dai_audio_voice_info *out, uint32_t max);
DAI_API uint32_t dai_audio_rejections(dai_audio_backend *b, dai_audio_rejection *out, uint32_t max);

/* Brings a finished stereo mix of 48 kHz to a loudness (LUFS, ITU-R BS.1770) with its
 * peaks below ceiling_db, but makes it at most most_db louder: a whisper stays one.
 * Returns the loudness it has then. */
DAI_API float dai_audio_master(float *stereo, uint32_t frames, float lufs, float ceiling_db, float most_db);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* DAI_AUDIO_CONTROL_H */
