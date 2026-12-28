// The audio.* calls of behaviours. Events are recorded even without a mixer, so
// a test can tell "silent" from "never asked to play".
#include "game_state.hpp"

#include "dai_audio_control.h"

#include <cmath>
#include <cstdio>

namespace daigame {
namespace {

constexpr float STOP_FADE_SECONDS = 0.05f;    // long enough to avoid a click

// One shots are skipped while a rewind fast forwards; music and the mix are a
// state and are steered all the way, or they would come out of it wrong.
bool sounds() {
    const State &g = state();
    return g.audio && g.feel.sound && !g.run.replaying;
}

bool has_mixer() { return state().audio && state().feel.sound; }

}  // namespace

void record_sound_event(const char *kind, const std::string &name, const std::string &detail, double value) {
    State &g = state();
    if (g.options.record_events)
        g.events.push_back(Event{ run_tick(), kind, name, detail, (float)value });
}

namespace {

// A parsed bank says nothing about sound coming out: a closed device or a
// misspelled event looks identical otherwise. One line each, once.
void tell_first(const char *event, uint32_t voice) {
    State &g = state();
    if (voice) {
        if (!g.audio_reported_ok) log("audio: first event '%s' started (voice %u) - the mixer is running", event, voice);
        g.audio_reported_ok = true;
        return;
    }
    if (!g.audio_reported_bad.insert(event).second) return;
    if (dai_audio_event_exists(g.audio, event)) log("audio: event '%s' did not start: no free voice, or the device never opened", event);
    else log("audio: the bank has no event '%s'", event);
}

dai_vec3 vec3_of(const double *p) { return { (float)p[0], (float)p[1], (float)p[2] }; }

double host_play(const char *event, const dai_script_sound *sound, void *) {
    State &g = state();
    if (!event || !*event) return 0;
    // "@key": the string table of the language names the sound, so a spoken line has one per tongue.
    const std::string named = *event == '@' ? translate(event) : std::string();
    if (!named.empty()) event = named.c_str();
    record_sound_event("audio", event, sound->switch_value ? sound->switch_value : "", sound->volume);
    if (!sounds()) return 0;
    dai_audio_event ev{};
    std::snprintf(ev.name, sizeof(ev.name), "%s", event);
    ev.volume = (float)(sound->volume > 0 ? sound->volume : 1.0);
    ev.pitch  = (float)(sound->pitch  > 0 ? sound->pitch  : 1.0);
    const dai_node follow = sound->follow < 0 ? DAI_INVALID_NODE : (dai_node)(uint32_t)sound->follow;
    if (sound->pos) {
        ev.is_3d = 1;
        ev.position = vec3_of(sound->pos);
    }
    if (follow != DAI_INVALID_NODE && live_transform(follow, &ev.position, nullptr)) ev.is_3d = 1;
    const dai_audio_play_options options = { sound->bus, sound->switch_group, sound->switch_value, 0.0f };
    const uint32_t voice = dai_audio_play_sound(g.audio, &ev, &options);
    if (voice && ev.is_3d) track_sound(voice, ev.position, follow);
    tell_first(event, voice);
    return (double)voice;
}

void host_stop(double handle, void *) {
    if (state().audio && handle > 0) dai_audio_stop(state().audio, (uint32_t)handle, STOP_FADE_SECONDS);
}

void host_listener(const double *pos, const double *fwd, void *) {
    State &g = state();
    if (!g.audio || !pos || !fwd) return;
    g.run.sounds.script_listener = true;
    g.run.sounds.listener = vec3_of(pos);
    dai_audio_listener(g.audio, vec3_of(pos), vec3_of(fwd), dai_vec3{ 0, 1, 0 }, dai_vec3{ 0, 0, 0 });
}

double host_music(const char *name, double intensity, void *) { return start_music(name, intensity); }

void host_intensity(double value, void *) {
    if (has_mixer()) dai_audio_music_intensity(state().audio, (float)value);
}

double host_stinger(const char *name, void *) {
    record_sound_event("music", name, "stinger", 1.0);
    return sounds() ? dai_audio_music_stinger(state().audio, name) : 0;
}

void host_music_stop(double fade_seconds, void *) {
    record_sound_event("music", state().music_name, "stop", fade_seconds);
    if (has_mixer()) dai_audio_music_stop(state().audio, (float)fade_seconds);
}

int host_playing(double handle, void *) {
    return state().audio && handle > 0 && dai_audio_playing(state().audio, (uint32_t)handle);
}

void host_set(double handle, int what, double value, void *) {
    if (!has_mixer() || handle <= 0) return;
    if (what == DAI_SOUND_VOLUME) dai_audio_volume(state().audio, (uint32_t)handle, (float)value);
    else dai_audio_pitch(state().audio, (uint32_t)handle, (float)value);
}

int host_param(double handle, const char *name, double value, void *) {
    return has_mixer() && handle > 0 &&
           dai_audio_param(state().audio, (uint32_t)handle, name, (float)value);
}

LiveSound *tracked(double handle) {
    for (LiveSound &sound : state().run.sounds.live)
        if ((double)sound.handle == handle) return &sound;
    return nullptr;
}

void host_move(double handle, const double *pos, void *) {
    LiveSound *sound = has_mixer() ? tracked(handle) : nullptr;
    if (!sound) return;
    sound->position = vec3_of(pos);
    sound->follow = DAI_INVALID_NODE;
    dai_audio_move(state().audio, sound->handle, sound->position, dai_vec3{ 0, 0, 0 });
}

// Only a sound that began in the world can be hung on a node.
void host_follow(double handle, double node, void *) {
    if (LiveSound *sound = tracked(handle))
        sound->follow = node < 0 ? DAI_INVALID_NODE : (dai_node)(uint32_t)node;
}

void host_set_switch(const char *group, const char *value, void *) {
    if (has_mixer()) dai_audio_switch(state().audio, group, value);
}

int host_state(const char *name, int on, double fade_seconds, void *) {
    return has_mixer() && dai_audio_state(state().audio, name, on, (float)fade_seconds);
}

int host_bus(const char *name, double volume, int mute, const char *effects, void *) {
    if (!has_mixer()) return 0;
    dai_audio_backend *audio = state().audio;
    int ok = 1;
    if (!std::isnan(volume)) ok &= dai_audio_bus_volume(audio, name, (float)volume);
    if (mute >= 0) ok &= dai_audio_bus_silence(audio, name, mute);
    if (effects) ok &= dai_audio_bus_effects(audio, name, effects);
    return ok;
}

int host_send(const char *from, const char *to, double level, void *) {
    return has_mixer() && dai_audio_bus_send(state().audio, from, to, (float)level);
}

int host_bus_param(const char *bus, int effect, const char *param, double value, void *) {
    return has_mixer() && dai_audio_bus_param(state().audio, bus, effect, param, (float)value);
}

const dai_script_audio_host g_audio_host = {
    host_play, host_stop, host_listener, nullptr, host_music, host_intensity, host_stinger,
    host_music_stop, host_playing, host_set, host_param, host_move, host_follow, host_set_switch,
    host_state, host_bus, host_send, host_bus_param,
};

}  // namespace

const dai_script_audio_host *audio_host() { return &g_audio_host; }

double start_music(const char *name, double intensity) {
    State &g = state();
    record_sound_event("music", name, "start", intensity);
    if (!has_mixer()) return 0;
    if (!dai_audio_music_start(g.audio, name, (float)intensity)) {
        log("audio: music '%s' did not start - no such set in the bank", name);
        return 0;
    }
    g.music_name = name;
    return 1;
}

void record_music_changes() {
    dai_audio_music_change change;
    while (dai_audio_music_poll(state().audio, &change)) {
        std::string layers;
        for (uint32_t i = 0; i < 8; ++i)
            if (change.layers >> i & 1u) layers += (layers.empty() ? "" : "+") + std::to_string(i);
        record_sound_event("music", state().music_name,
               "bar " + std::to_string(change.bar) + " layers " + (layers.empty() ? "none" : layers),
               change.intensity);
    }
}

double play_sound(const char *event, const dai_script_sound &sound) {
    return host_play(event, &sound, nullptr);
}

void play_at(const char *event, const double *pos, double volume, double pitch) {
    const dai_script_sound sound = { pos, volume, pitch, nullptr, nullptr, nullptr, -1.0 };
    host_play(event, &sound, nullptr);
}

}  // namespace daigame
