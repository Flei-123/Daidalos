// The `voice` global of behaviours, see include/dai_script_voice.h.
#include "dai_script_audio_options.hpp"

#include <cstring>
#include <string>

namespace {

using daiscript::SoundRequest;

dai_script *bound(JSContext *ctx) {
    dai_script *s = self_of(ctx);
    return s->has_voice ? s : nullptr;
}

void set(JSContext *ctx, JSValueConst object, const char *key, JSValue value) {
    JS_SetPropertyStr(ctx, object, key, value);
}

// voice, lang and tempo describe the words; everything else is how the sound starts.
bool read_voice_option(JSContext *ctx, const char *key, JSValueConst v, JSValueConst request,
                       JSValueConst sing, SoundRequest *r) {
    if (!std::strcmp(key, "voice") || !std::strcmp(key, "lang")) {
        set(ctx, request, key, JS_DupValue(ctx, v));
        return true;
    }
    if (!std::strcmp(key, "tempo") && JS_IsObject(sing)) {
        set(ctx, sing, key, JS_DupValue(ctx, v));
        return true;
    }
    return daiscript::read_option(ctx, key, v, r);
}

bool read_voice_options(JSContext *ctx, JSValueConst options, JSValueConst request, JSValueConst sing,
                        SoundRequest *r) {
    JSPropertyEnum *keys = nullptr;
    uint32_t count = 0;
    if (JS_GetOwnPropertyNames(ctx, &keys, &count, options, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
        return false;
    std::string wrong;
    for (uint32_t i = 0; i < count && wrong.empty(); ++i) {
        const char *key = JS_AtomToCString(ctx, keys[i].atom);
        JSValue v = JS_GetProperty(ctx, options, keys[i].atom);
        if (key && !JS_IsUndefined(v) && !read_voice_option(ctx, key, v, request, sing, r)) wrong = key;
        JS_FreeCString(ctx, key);
        JS_FreeValue(ctx, v);
    }
    JS_FreePropertyEnum(ctx, keys, count);
    if (wrong.empty()) return true;
    JS_ThrowTypeError(ctx, "voice: bad option '%s'", wrong.c_str());
    return false;
}

// Fills in the game's language and hands the finished request to the host.
JSValue start(JSContext *ctx, dai_script *s, JSValueConst request, const SoundRequest &r) {
    JSValue lang = JS_GetPropertyStr(ctx, request, "lang");
    if (JS_IsUndefined(lang) && s->voice.language)
        set(ctx, request, "lang", JS_NewString(ctx, s->voice.language(s->voice.user)));
    JS_FreeValue(ctx, lang);
    JSValue json = JS_JSONStringify(ctx, request, JS_UNDEFINED, JS_UNDEFINED);
    if (JS_IsException(json)) return JS_EXCEPTION;
    char error[256] = { 0 };
    const double handle = s->voice.speak(str(ctx, json).c_str(), &r.sound, error, sizeof(error), s->voice.user);
    JS_FreeValue(ctx, json);
    if (error[0]) return JS_ThrowTypeError(ctx, "voice: %s", error);
    return JS_NewFloat64(ctx, handle);
}

JSValue run(JSContext *ctx, dai_script *s, JSValueConst request, JSValueConst sing,
            int argc, JSValueConst *argv) {
    SoundRequest r;
    if (argc > 1 && JS_IsObject(argv[1]) && !read_voice_options(ctx, argv[1], request, sing, &r))
        return JS_EXCEPTION;
    return start(ctx, s, request, r);
}

JSValue js_say(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->voice.speak || argc < 1) return JS_NewFloat64(ctx, 0);
    const std::string given = str(ctx, argv[0]);
    char found[1024] = { 0 };
    const char *words = s->voice.text ? s->voice.text(given.c_str(), found, sizeof(found), s->voice.user)
                                      : given.c_str();
    JSValue request = JS_NewObject(ctx);
    set(ctx, request, "text", JS_NewString(ctx, words));
    const JSValue result = run(ctx, s, request, JS_UNDEFINED, argc, argv);
    JS_FreeValue(ctx, request);
    return result;
}

JSValue js_sing(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    if (!s || !s->voice.speak || argc < 1) return JS_NewFloat64(ctx, 0);
    JSValue request = JS_NewObject(ctx), sing = JS_NewObject(ctx);
    set(ctx, sing, "notes", JS_DupValue(ctx, argv[0]));
    set(ctx, request, "sing", JS_DupValue(ctx, sing));
    const JSValue result = run(ctx, s, request, sing, argc, argv);
    JS_FreeValue(ctx, sing);
    JS_FreeValue(ctx, request);
    return result;
}

JSValue words_of(JSContext *ctx, const dai_script_line &line) {
    JSValue words = JS_NewArray(ctx);
    for (uint32_t i = 0; i < line.word_count; ++i) {
        JSValue o = JS_NewObject(ctx);
        set(ctx, o, "start", JS_NewFloat64(ctx, line.words[i].start));
        set(ctx, o, "end", JS_NewFloat64(ctx, line.words[i].end));
        set(ctx, o, "text", JS_NewString(ctx, line.words[i].text));
        JS_SetPropertyUint32(ctx, words, i, o);
    }
    return words;
}

JSValue js_info(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    dai_script *s = bound(ctx);
    dai_script_line line{};
    if (!s || !s->voice.line || argc < 1 || !s->voice.line(num(ctx, argv[0]), &line, s->voice.user))
        return JS_NULL;
    JSValue mouth = JS_NewArray(ctx);
    for (uint32_t i = 0; i < line.mouth_count; ++i)
        JS_SetPropertyUint32(ctx, mouth, i, JS_NewFloat64(ctx, line.mouth[i]));
    JSValue info = JS_NewObject(ctx);
    set(ctx, info, "seconds", JS_NewFloat64(ctx, line.seconds));
    set(ctx, info, "words", words_of(ctx, line));
    set(ctx, info, "mouth", mouth);
    set(ctx, info, "mouthRate", JS_NewFloat64(ctx, line.mouth_rate));
    return info;
}

}  // namespace

void dai_script_bind_voice(dai_script *s, const dai_script_voice_host *host) {
    if (!s || !host) return;
    s->voice = *host;
    s->has_voice = 1;
    JSValue global = JS_GetGlobalObject(s->ctx);
    JSValue voice = JS_NewObject(s->ctx);
    set(s->ctx, voice, "say", JS_NewCFunction(s->ctx, js_say, "say", 2));
    set(s->ctx, voice, "sing", JS_NewCFunction(s->ctx, js_sing, "sing", 2));
    set(s->ctx, voice, "info", JS_NewCFunction(s->ctx, js_info, "info", 1));
    set(s->ctx, global, "voice", voice);
    JS_FreeValue(s->ctx, global);
}
