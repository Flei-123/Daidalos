#include "dai_script_compiled.hpp"

#include <cstring>

namespace {

// Stays empty if the text does not compile; the caller's plain eval then reports why.
void compile(JSContext *ctx, CompiledSource &what) {
    JSValue function = JS_Eval(ctx, what.source, std::strlen(what.source), what.name,
                               JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(function)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    size_t size = 0;
    uint8_t *bytes = JS_WriteObject(ctx, &size, function, JS_WRITE_OBJ_BYTECODE);
    if (bytes) what.bytecode.assign(bytes, bytes + size);
    js_free(ctx, bytes);
    JS_FreeValue(ctx, function);
}

} // namespace

JSValue eval_compiled(JSContext *ctx, CompiledSource &what) {
    std::call_once(what.once, compile, ctx, what);
    if (what.bytecode.empty())
        return JS_Eval(ctx, what.source, std::strlen(what.source), what.name, JS_EVAL_TYPE_GLOBAL);
    JSValue function = JS_ReadObject(ctx, what.bytecode.data(), what.bytecode.size(), JS_READ_OBJ_BYTECODE);
    if (JS_IsException(function)) return function;
    return JS_EvalFunction(ctx, function);      // takes the function
}
