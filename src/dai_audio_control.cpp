// Daidalos - running sounds, named buses, mix states and introspection.
#include "dai_audio_control.h"

#include "dai_audio_internal.hpp"
#ifndef DAI_NO_AUDIO
#include "aulos_studio.h"
#endif

#include <cstdio>

#ifndef DAI_NO_AUDIO
#define LIVE(b) (b)
#else
#define LIVE(b) ((void)(b), false)
#endif

extern "C" {

uint32_t dai_audio_play_sound(dai_audio_backend *b, const dai_audio_event *ev,
                              const dai_audio_play_options *options) {
    if (!ev || !LIVE(b)) return 0;
#ifndef DAI_NO_AUDIO
    aul_play_options o = {};
    if (options) {
        o.bus = options->bus;
        o.switch_group = options->switch_group;
        o.switch_value = options->switch_value;
        o.occlusion = options->occlusion;
    }
    o.spatial = ev->is_3d;
    o.position = { ev->position.x, ev->position.y, ev->position.z };
    o.volume = ev->volume;
    o.pitch = ev->pitch;
    return aul_play_ex(b->sys, ev->name, &o, nullptr);
#else
    (void)options;
    return 0;
#endif
}

int dai_audio_playing(dai_audio_backend *b, uint32_t instance) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) ? aul_is_playing(b->sys, instance) : 0;
#else
    (void)b; (void)instance; return 0;
#endif
}

void dai_audio_volume(dai_audio_backend *b, uint32_t instance, float volume) {
#ifndef DAI_NO_AUDIO
    if (LIVE(b)) aul_set_volume(b->sys, instance, volume);
#else
    (void)b; (void)instance; (void)volume;
#endif
}

void dai_audio_pitch(dai_audio_backend *b, uint32_t instance, float pitch) {
#ifndef DAI_NO_AUDIO
    if (LIVE(b)) aul_set_pitch(b->sys, instance, pitch);
#else
    (void)b; (void)instance; (void)pitch;
#endif
}

int dai_audio_param(dai_audio_backend *b, uint32_t instance, const char *name, float value) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) ? aul_set_parameter(b->sys, instance, name, value) : 0;
#else
    (void)b; (void)instance; (void)name; (void)value; return 0;
#endif
}

void dai_audio_occlusion(dai_audio_backend *b, uint32_t instance, float amount) {
#ifndef DAI_NO_AUDIO
    if (LIVE(b)) aul_set_occlusion(b->sys, instance, amount);
#else
    (void)b; (void)instance; (void)amount;
#endif
}

void dai_audio_pause_voices(dai_audio_backend *b, int paused, const char *except_bus) {
#ifndef DAI_NO_AUDIO
    if (LIVE(b)) aul_pause_voices(b->sys, paused, except_bus);
#else
    (void)b; (void)paused; (void)except_bus;
#endif
}

void dai_audio_switch(dai_audio_backend *b, const char *group, const char *value) {
#ifndef DAI_NO_AUDIO
    if (LIVE(b)) aul_set_switch(b->sys, group, value);
#else
    (void)b; (void)group; (void)value;
#endif
}

int dai_audio_state(dai_audio_backend *b, const char *name, int active, float fade_seconds) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) && aul_set_state(b->sys, name, active, fade_seconds) == AUL_OK ? 1 : 0;
#else
    (void)b; (void)name; (void)active; (void)fade_seconds; return 0;
#endif
}

int dai_audio_bus_create(dai_audio_backend *b, const char *bus, const char *parent) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) ? aul_ensure_bus(b->sys, bus, parent) : 0;
#else
    (void)b; (void)bus; (void)parent; return 0;
#endif
}

int dai_audio_bus_volume(dai_audio_backend *b, const char *bus, float volume) {
#ifndef DAI_NO_AUDIO
    /* aulos ignores unknown buses silently; reading back tells them apart */
    if (!LIVE(b) || !bus) return 0;
    aul_set_bus_volume(b->sys, bus, volume);
    return aul_get_bus_volume(b->sys, bus) == (volume < 0.0f ? 0.0f : volume) ? 1 : 0;
#else
    (void)b; (void)bus; (void)volume; return 0;
#endif
}

int dai_audio_bus_silence(dai_audio_backend *b, const char *bus, int muted) {
#ifndef DAI_NO_AUDIO
    if (!LIVE(b) || !bus) return 0;
    aul_set_bus_mute(b->sys, bus, muted);
    return aul_get_bus_mute(b->sys, bus) == (muted ? 1 : 0) ? 1 : 0;
#else
    (void)b; (void)bus; (void)muted; return 0;
#endif
}

int dai_audio_bus_effects(dai_audio_backend *b, const char *bus, const char *effects_json) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) && aul_set_bus_effects(b->sys, bus, effects_json) == AUL_OK ? 1 : 0;
#else
    (void)b; (void)bus; (void)effects_json; return 0;
#endif
}

int dai_audio_bus_send(dai_audio_backend *b, const char *bus, const char *to, float level) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) && aul_set_bus_send(b->sys, bus, to, level) == AUL_OK ? 1 : 0;
#else
    (void)b; (void)bus; (void)to; (void)level; return 0;
#endif
}

int dai_audio_bus_param(dai_audio_backend *b, const char *bus, int effect, const char *param, float value) {
#ifndef DAI_NO_AUDIO
    return LIVE(b) && aul_set_bus_effect_param(b->sys, bus, effect, param, value) == AUL_OK ? 1 : 0;
#else
    (void)b; (void)bus; (void)effect; (void)param; (void)value; return 0;
#endif
}

uint32_t dai_audio_voice_list(dai_audio_backend *b, dai_audio_voice_info *out, uint32_t max) {
    if (!out || !LIVE(b)) return 0;
    uint32_t count = 0;
#ifndef DAI_NO_AUDIO
    aul_voice_info voices[128];
    count = aul_get_voices(b->sys, voices, max < 128 ? max : 128);
    for (uint32_t i = 0; i < count; ++i) {
        const aul_voice_info &v = voices[i];
        dai_audio_voice_info &o = out[i];
        o = dai_audio_voice_info{ v.instance, {0}, {0}, v.volume, v.pitch, v.lowpass_hz, v.occlusion,
                                  v.delayed, v.spatial };
        std::snprintf(o.event, sizeof(o.event), "%s", v.event);
        std::snprintf(o.bus, sizeof(o.bus), "%s", v.bus);
    }
#else
    (void)max;
#endif
    return count;
}

uint32_t dai_audio_rejections(dai_audio_backend *b, dai_audio_rejection *out, uint32_t max) {
    if (!out || !LIVE(b)) return 0;
    uint32_t count = 0;
#ifndef DAI_NO_AUDIO
    aul_rejection list[32];
    count = aul_get_rejections(b->sys, list, max < 32 ? max : 32);
    for (uint32_t i = 0; i < count; ++i) {
        out[i].seconds = list[i].seconds;
        std::snprintf(out[i].event, sizeof(out[i].event), "%s", list[i].event);
        out[i].reason = aul_play_status_name(list[i].reason);
    }
#else
    (void)max;
#endif
    return count;
}

float dai_audio_master(float *stereo, uint32_t frames, float lufs, float ceiling_db, float most_db) {
#ifndef DAI_NO_AUDIO
    return aul_studio_master(stereo, frames, lufs, ceiling_db, most_db);
#else
    (void)stereo; (void)frames; (void)ceiling_db; (void)most_db;
    return lufs;
#endif
}

} // extern "C"
