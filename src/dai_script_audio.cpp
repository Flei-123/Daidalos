// The `audio` global of behaviours, see include/dai_script_audio.h.
#include "dai_script.h"
#include "dai_script_internal.hpp"

#include <cmath>
#include <cstring>
#include <string>

namespace {

const double NO_NODE = -1.0;

dai_script *bound(JSContext *ctx) {
    dai_script *s = self_of(ctx);
    return s->has_audio ? s : nullptr;
}

bool has_value(JSContext *ctx, JSValueConst object, const char *key, JSValue *out) {
    *out = JS_GetPropertyStr(ctx, object, key);
    if (!JS_IsUndefined(*out) && !JS_IsNull(*out)) return true;
    JS_FreeValue(ctx, *out);
    return false;
}

void read_vec3(JSContext *ctx, JSValueConst array, double *xyz) {
    for (uint32_t i = 0; i < 3; ++i) {
        JSValue v = JS_GetPropertyUint32(ctx, array, i);
        xyz[i] = num(ctx, v);
        JS_FreeValue(ctx, v);
    }
}

// The options of one start, with the strings it points into.
struct SoundRequest {
    dai_script_sound sound{ nullptr, 1.0, 1.0, nullptr, nullptr, nullptr, NO_NODE };
    double pos[3] = { 0, 0, 0 };
    std::string bus, group, value;
};

// {surface: "snow"}: one switch per start.
bool read_switch(JSContext *ctx, JSValueConst object, SoundRequest *r) {
    JSPropertyEnum *keys = nullptr;
    uint32_t count = 0;
    if (!JS_IsObject(object) ||
        JS_GetOwnPropertyNames(ctx, &keys, &count, object, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
        return false;
    if (count == 1) {
        const char *group = JS_AtomToCString(ctx, keys[0].atom);
        JSValue value = JS_GetProperty(ctx, object, keys[0].atom);
        r->group = group ? group : "";
        r->value = str(ctx, value);
        JS_FreeCString(ctx, group);
        JS_FreeValue(ctx, value);
        r->sound.switch_group = r->group.c_str();
        r->sound.switch_value = r->value.c_str();
    }
    JS_FreePropertyEnum(ctx, keys, count);
    return count == 1;
}

bool read_option(JSContext *ctx, const char *key, JSValueConst v, SoundRequest *r) {
    if (!std::strcmp(key, "volume")) r->sound.volume = num(ctx, v, 1.0);
    else if (!std::strcmp(key, "pitch")) r->sound.pitch = num(ctx, v, 1.0);
    else if (!std::strcmp(key, "follow")) r->sound.follow = num(ctx, v, NO_NODE);
    else if (!std::strcmp(key, "bus")) { r->bus = str(ctx, v); r->sound.bus = r->bus.c_str(); }
    else if (!std::strcmp(key, "at")) { read_vec3(ctx, v, r->pos); r->sound.pos = r->pos; }
    else if (!std::strcmp(key, "switch")) return read_switch(ctx, v, r);
    else return false;
    return true;
}

// Fills the request from an options object; false with a thrown TypeError.
bool read_options(JSContext *ctx, JSValueConst object, SoundRequest *r) {
    JSPropertyEnum *keys = nullptr;
    uint32_t count = 0;
    if (JS_GetOwnPropertyNames(ctx, &keys, &count, object, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
        return false;
    std::string wrong;
    for (uint32_t i = 0; i < count && wrong.empty(); ++i) {
        const char *key = JS_AtomToCString(ctx, keys[i].atom);
        JSValue v = JS_GetProperty(ctx, object, keys[i].atom);
        if (key && !JS_IsUndefined(v) && !read_option(ctx, key, v, r)) wrong = key;
        JS_FreeCString(ctx, key);
        JS_FreeValue(ctx, v);
    }
    JS_FreePropertyEnum(ctx, keys, count);
    if (wrong.empty()) return true;
    JS_ThrowTypeError(ctx, "audio.play: bad option '%s'", wrong.c_str());
    return false;
}

// (name[, ...]) and (name, x, y, z[, ...]); what follows is volume and pitch
// or one options object.
JSValue play(JSContext *ctx, int argc, JSValueConst *argv, bool spatial) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.play || argc < 1) return JS_NewFloat64(ctx, 0);
    const std::string name = str(ctx, argv[0]);
    SoundRequest r;
    int extra = 1;
    if (spatial) {
        for (int i = 0; i < 3; ++i) r.pos[i] = argc > i + 1 ? num(ctx, argv[i + 1]) : 0.0;
        r.sound.pos = r.pos;
        extra = 4;
    }
    if (argc > extra && JS_IsObject(argv[extra])) {
        if (!read_options(ctx, argv[extra], &r)) return JS_EXCEPTION;
    } else {
        if (argc > extra) r.sound.volume = num(ctx, argv[extra], 1.0);
        if (argc > extra + 1) r.sound.pitch = num(ctx, argv[extra + 1], 1.0);
    }
    return JS_NewFloat64(ctx, s->audio.play(name.c_str(), &r.sound, s->audio.user));
}

JSValue js_play(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    return play(ctx, argc, argv, false);
}
JSValue js_play3d(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    return play(ctx, argc, argv, true);
}

JSValue js_stop(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (s && s->audio.stop && argc >= 1) s->audio.stop(num(ctx, argv[0]), s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_playing(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    const bool yes = s && s->audio.playing && argc >= 1 && s->audio.playing(num(ctx, argv[0]), s->audio.user);
    return JS_NewBool(ctx, yes);
}

// volume and pitch of a running sound; `what` is the function's magic number.
JSValue js_set(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv, int what) {
    dai_script *s = bound(ctx);
    if (s && s->audio.set && argc >= 2)
        s->audio.set(num(ctx, argv[0]), what, num(ctx, argv[1], 1.0), s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_param(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.param || argc < 3) return JS_NewBool(ctx, 0);
    const std::string name = str(ctx, argv[1]);
    return JS_NewBool(ctx, s->audio.param(num(ctx, argv[0]), name.c_str(), num(ctx, argv[2]), s->audio.user));
}

JSValue js_move(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.move || argc < 4) return JS_UNDEFINED;
    double pos[3];
    for (int i = 0; i < 3; ++i) pos[i] = num(ctx, argv[i + 1]);
    s->audio.move(num(ctx, argv[0]), pos, s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_follow(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (s && s->audio.follow && argc >= 2)
        s->audio.follow(num(ctx, argv[0]), num(ctx, argv[1], NO_NODE), s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_set_switch(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (s && s->audio.set_switch && argc >= 2)
        s->audio.set_switch(str(ctx, argv[0]).c_str(), str(ctx, argv[1]).c_str(), s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_state(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.state || argc < 2) return JS_NewBool(ctx, 0);
    const std::string name = str(ctx, argv[0]);
    const double fade = argc > 2 ? num(ctx, argv[2], -1.0) : -1.0;
    return JS_NewBool(ctx, s->audio.state(name.c_str(), JS_ToBool(ctx, argv[1]), fade, s->audio.user));
}

// audio.bus(name, {volume, mute, effects})
JSValue js_bus(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.bus || argc < 2 || !JS_IsObject(argv[1])) return JS_NewBool(ctx, 0);
    const std::string name = str(ctx, argv[0]);
    double volume = std::nan("");
    int mute = -1;
    std::string effects;
    JSValue v;
    if (has_value(ctx, argv[1], "volume", &v)) { volume = num(ctx, v, 1.0); JS_FreeValue(ctx, v); }
    if (has_value(ctx, argv[1], "mute", &v)) { mute = JS_ToBool(ctx, v); JS_FreeValue(ctx, v); }
    if (has_value(ctx, argv[1], "effects", &v)) {
        JSValue json = JS_JSONStringify(ctx, v, JS_UNDEFINED, JS_UNDEFINED);
        effects = str(ctx, json);
        JS_FreeValue(ctx, json);
        JS_FreeValue(ctx, v);
    }
    return JS_NewBool(ctx, s->audio.bus(name.c_str(), volume, mute,
                                        effects.empty() ? nullptr : effects.c_str(), s->audio.user));
}

JSValue js_send(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.send || argc < 3) return JS_NewBool(ctx, 0);
    return JS_NewBool(ctx, s->audio.send(str(ctx, argv[0]).c_str(), str(ctx, argv[1]).c_str(),
                                         num(ctx, argv[2]), s->audio.user));
}

JSValue js_bus_param(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.bus_param || argc < 4) return JS_NewBool(ctx, 0);
    return JS_NewBool(ctx, s->audio.bus_param(str(ctx, argv[0]).c_str(), (int)num(ctx, argv[1]),
                                              str(ctx, argv[2]).c_str(), num(ctx, argv[3]), s->audio.user));
}

JSValue js_listener(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.listener) return JS_UNDEFINED;
    double pos[3] = { 0, 0, 0 }, fwd[3] = { 0, 0, -1 };
    for (int i = 0; i < 3; ++i) if (argc > i) pos[i] = num(ctx, argv[i]);
    for (int i = 0; i < 3; ++i) if (argc > i + 3) fwd[i] = num(ctx, argv[i + 3]);
    s->audio.listener(pos, fwd, s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_music(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.music || argc < 1) return JS_NewBool(ctx, 0);
    const std::string name = str(ctx, argv[0]);
    const double start = argc > 1 ? num(ctx, argv[1]) : 0.0;
    return JS_NewBool(ctx, s->audio.music(name.c_str(), start, s->audio.user) != 0);
}

JSValue js_intensity(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (s && s->audio.intensity && argc >= 1) s->audio.intensity(num(ctx, argv[0]), s->audio.user);
    return JS_UNDEFINED;
}

JSValue js_stinger(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->audio.stinger || argc < 1) return JS_NewBool(ctx, 0);
    return JS_NewBool(ctx, s->audio.stinger(str(ctx, argv[0]).c_str(), s->audio.user) != 0);
}

JSValue js_music_stop(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (s && s->audio.music_stop)
        s->audio.music_stop(argc >= 1 ? num(ctx, argv[0]) : 1.0, s->audio.user);
    return JS_UNDEFINED;
}

struct Binding {
    const char *name;
    JSCFunction *function;
    int length;
};

const Binding BINDINGS[] = {
    { "play", js_play, 3 },           { "play3d", js_play3d, 6 },     { "stop", js_stop, 1 },
    { "playing", js_playing, 1 },     { "param", js_param, 3 },       { "move", js_move, 4 },
    { "follow", js_follow, 2 },       { "setSwitch", js_set_switch, 2 },
    { "state", js_state, 3 },         { "bus", js_bus, 2 },           { "send", js_send, 3 },
    { "busParam", js_bus_param, 4 },  { "listener", js_listener, 6 }, { "music", js_music, 2 },
    { "intensity", js_intensity, 1 }, { "stinger", js_stinger, 1 },
    { "musicStop", js_music_stop, 1 },
};

}  // namespace

void dai_script_bind_audio(dai_script *s, const dai_script_audio_host *host) {
    if (!s || !host) return;
    s->audio = *host;
    s->has_audio = 1;
    JSValue global = JS_GetGlobalObject(s->ctx);
    JSValue audio = JS_NewObject(s->ctx);
    for (const Binding &b : BINDINGS)
        JS_SetPropertyStr(s->ctx, audio, b.name, JS_NewCFunction(s->ctx, b.function, b.name, b.length));
    JS_SetPropertyStr(s->ctx, audio, "volume",
                      JS_NewCFunctionMagic(s->ctx, js_set, "volume", 2, JS_CFUNC_generic_magic, DAI_SOUND_VOLUME));
    JS_SetPropertyStr(s->ctx, audio, "pitch",
                      JS_NewCFunctionMagic(s->ctx, js_set, "pitch", 2, JS_CFUNC_generic_magic, DAI_SOUND_PITCH));
    JS_SetPropertyStr(s->ctx, global, "audio", audio);
    JS_FreeValue(s->ctx, global);
}
