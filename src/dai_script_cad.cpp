// The native half of kit.cad (include/kit/cad.inl): hands a recipe to whoever
// hosts the CAD kernel. Without a host there is no `__cad`.
#include "dai_script_internal.hpp"

namespace {

JSValue js_cad(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    const dai_script *s = self_of(ctx);
    if (!s->cad.build || argc < 3) return JS_ThrowInternalError(ctx, "no CAD kernel here");
    const std::string recipe = str(ctx, argv[0]), overrides = str(ctx, argv[1]), files = str(ctx, argv[2]);
    const char *answer = "";
    if (s->cad.build(recipe.c_str(), overrides.c_str(), files.c_str(), &answer, s->cad.user) != 0)
        return JS_ThrowRangeError(ctx, "%s", answer);
    return JS_NewString(ctx, answer);
}

}  // namespace

void dai_script_bind_cad(dai_script *s, const dai_script_cad_host *host) {
    if (!s || !host) return;
    s->cad = *host;
    JSValue global = JS_GetGlobalObject(s->ctx);
    JS_SetPropertyStr(s->ctx, global, "__cad", JS_NewCFunction(s->ctx, js_cad, "__cad", 3));
    JS_FreeValue(s->ctx, global);
}
