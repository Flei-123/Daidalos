/* Daidalos - speech and song made at run time by Aulos' synthesizer (format:
 * aulos_voice.h). Without audio (DAI_NO_AUDIO) rendering fails with a reason. */
#ifndef DAI_AUDIO_VOICE_H
#define DAI_AUDIO_VOICE_H

#include "dai_audio.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct dai_speech dai_speech;

typedef struct dai_speech_word {
    float       start, end;     /* seconds; text is a word or a SAMPA sound */
    const char *text;
} dai_speech_word;

/* Same request, same samples. NULL on failure, err says why. */
DAI_API dai_speech *dai_speech_render(const char *request_json, char *err, size_t err_len);
DAI_API void        dai_speech_free(dai_speech *speech);
DAI_API float       dai_speech_seconds(const dai_speech *speech);
DAI_API uint32_t    dai_speech_word_count(const dai_speech *speech);
DAI_API uint32_t    dai_speech_phone_count(const dai_speech *speech);
DAI_API dai_speech_word dai_speech_word_at(const dai_speech *speech, uint32_t index);
DAI_API dai_speech_word dai_speech_phone_at(const dai_speech *speech, uint32_t index);
/* Mouth opening 0..1, `rate` values per second (for lips). */
DAI_API uint32_t    dai_speech_mouth(const dai_speech *speech, const float **values, uint32_t *rate);
DAI_API int         dai_speech_save(const dai_speech *speech, const char *wav_path);

/* Makes the speech an event of this name on `bus`, so it plays like any sound.
 * A known name is kept. 0 = the mixer has no room or no backend. */
DAI_API int dai_audio_add_speech(dai_audio_backend *b, const char *name,
                                 const dai_speech *speech, const char *bus);

#ifdef __cplusplus
}
#endif

#endif /* DAI_AUDIO_VOICE_H */
