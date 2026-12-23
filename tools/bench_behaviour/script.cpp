#include "script.hpp"
#include "world.hpp"
#include "quickjs.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace bench {

struct Script {
    JSRuntime *runtime;
    JSContext *context;
    JSValue frame;
};

static JSValue js_get_num(JSContext *c, JSValueConst, int, JSValueConst *argv) {
    int32_t entity = 0;
    JS_ToInt32(c, &entity, argv[0]);
    const char *prop = JS_ToCString(c, argv[1]);
    double value = world.get(entity, prop);
    JS_FreeCString(c, prop);
    return JS_NewFloat64(c, value);
}

static JSValue js_set_num(JSContext *c, JSValueConst, int, JSValueConst *argv) {
    int32_t entity = 0;
    double value = 0.0;
    JS_ToInt32(c, &entity, argv[0]);
    JS_ToFloat64(c, &value, argv[2]);
    const char *prop = JS_ToCString(c, argv[1]);
    world.set(entity, prop, value);
    JS_FreeCString(c, prop);
    return JS_UNDEFINED;
}

Script *script_load(const char *path) {
    std::ifstream file(path);
    if (!file) { std::fprintf(stderr, "cannot read %s\n", path); return nullptr; }
    std::stringstream text;
    text << file.rdbuf();
    const std::string code = text.str();

    Script *s = new Script();
    s->runtime = JS_NewRuntime();
    s->context = JS_NewContext(s->runtime);
    JSValue global = JS_GetGlobalObject(s->context);
    JS_SetPropertyStr(s->context, global, "getNum", JS_NewCFunction(s->context, js_get_num, "getNum", 2));
    JS_SetPropertyStr(s->context, global, "setNum", JS_NewCFunction(s->context, js_set_num, "setNum", 3));
    JSValue result = JS_Eval(s->context, code.c_str(), code.size(), path, JS_EVAL_TYPE_GLOBAL);
    s->frame = JS_GetPropertyStr(s->context, global, "frame");
    JS_FreeValue(s->context, global);
    const bool ok = !JS_IsException(result) && JS_IsFunction(s->context, s->frame);
    JS_FreeValue(s->context, result);
    if (ok) return s;
    std::fprintf(stderr, "%s does not define frame()\n", path);
    script_free(s);
    return nullptr;
}

bool script_frame(Script *s, float dt) {
    for (int i = 0; i < OBJECTS; ++i) {
        JSValue args[2] = { JS_NewInt32(s->context, i), JS_NewFloat64(s->context, dt) };
        JSValue result = JS_Call(s->context, s->frame, JS_UNDEFINED, 2, args);
        const bool failed = JS_IsException(result);
        JS_FreeValue(s->context, result);
        if (failed) return false;
    }
    return true;
}

void script_free(Script *s) {
    JS_FreeValue(s->context, s->frame);
    JS_FreeContext(s->context);
    JS_FreeRuntime(s->runtime);
    delete s;
}

}  // namespace bench
