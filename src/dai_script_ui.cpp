// JS objects into the plain data tree of dai_uikit.h, and actions back.
#include "dai_script_internal.hpp"
#include "dai_script_ui.h"

namespace {

// A tree deeper than this is a script that nests itself.
constexpr int DEEPEST = 32;

bool value_of(JSContext *ctx, JSValueConst v, int depth, daiui::Value *out);

bool list_of(JSContext *ctx, JSValueConst v, int depth, daiui::Value *out) {
    JSValue length = JS_GetPropertyStr(ctx, v, "length");
    const int count = (int)num(ctx, length);
    JS_FreeValue(ctx, length);
    out->type = daiui::Value::LIST;
    for (int i = 0; i < count; ++i) {
        JSValue item = JS_GetPropertyUint32(ctx, v, (uint32_t)i);
        daiui::Value entry;
        const bool ok = value_of(ctx, item, depth + 1, &entry);
        JS_FreeValue(ctx, item);
        if (!ok) return false;
        out->list.push_back(std::move(entry));
    }
    return true;
}

// Calls `each(name, value)` for the own string properties of an object.
template <typename Each>
bool properties(JSContext *ctx, JSValueConst v, Each each) {
    JSPropertyEnum *names = nullptr;
    uint32_t count = 0;
    if (JS_GetOwnPropertyNames(ctx, &names, &count, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) return false;
    bool ok = true;
    for (uint32_t i = 0; i < count; ++i) {
        const char *name = JS_AtomToCString(ctx, names[i].atom);
        JSValue value = JS_GetProperty(ctx, v, names[i].atom);
        if (ok && name) ok = each(name, value);
        JS_FreeValue(ctx, value);
        if (name) JS_FreeCString(ctx, name);
        JS_FreeAtom(ctx, names[i].atom);
    }
    js_free(ctx, names);
    return ok;
}

bool value_of(JSContext *ctx, JSValueConst v, int depth, daiui::Value *out) {
    if (depth > DEEPEST || JS_IsFunction(ctx, v)) return false;
    if (JS_IsUndefined(v) || JS_IsNull(v)) return true;
    if (JS_IsBool(v)) { *out = daiui::Value(JS_ToBool(ctx, v) != 0); return true; }
    if (JS_IsNumber(v)) { *out = daiui::Value(num(ctx, v)); return true; }
    if (JS_IsString(v)) { *out = daiui::Value(str(ctx, v)); return true; }
    if (JS_IsArray(v)) return list_of(ctx, v, depth, out);
    out->type = daiui::Value::MAP;
    return properties(ctx, v, [&](const char *name, JSValueConst value) {
        daiui::Value entry;
        if (!value_of(ctx, value, depth + 1, &entry)) return false;
        out->map.emplace_back(name, std::move(entry));
        return true;
    });
}

bool node_of(JSContext *ctx, JSValueConst v, int depth, daiui::Node *out);

// Children may be nested arrays, and null or false for "not now".
bool children_of(JSContext *ctx, JSValueConst v, int depth, std::vector<daiui::Node> *out) {
    if (JS_IsUndefined(v) || JS_IsNull(v) || (JS_IsBool(v) && !JS_ToBool(ctx, v))) return true;
    if (depth > DEEPEST) return false;
    if (!JS_IsArray(v)) {
        out->emplace_back();
        return node_of(ctx, v, depth, &out->back());
    }
    JSValue length = JS_GetPropertyStr(ctx, v, "length");
    const int count = (int)num(ctx, length);
    JS_FreeValue(ctx, length);
    bool ok = true;
    for (int i = 0; ok && i < count; ++i) {
        JSValue item = JS_GetPropertyUint32(ctx, v, (uint32_t)i);
        ok = children_of(ctx, item, depth + 1, out);
        JS_FreeValue(ctx, item);
    }
    return ok;
}

bool node_of(JSContext *ctx, JSValueConst v, int depth, daiui::Node *out) {
    if (!JS_IsObject(v)) return false;
    return properties(ctx, v, [&](const char *name, JSValueConst value) {
        const std::string prop = name;
        if (prop == "type") { out->type = str(ctx, value); return true; }
        if (prop == "children") return children_of(ctx, value, depth + 1, &out->children);
        daiui::Value converted;
        if (!value_of(ctx, value, depth + 1, &converted)) return false;
        out->props.emplace_back(prop, std::move(converted));
        return true;
    });
}

const dai_script_ui_host &host_of(JSContext *ctx) { return self_of(ctx)->ui; }

JSValue js_of(JSContext *ctx, const daiui::Value &v) {
    if (v.type == daiui::Value::BOOL) return JS_NewBool(ctx, v.boolean);
    if (v.type == daiui::Value::NUMBER) return JS_NewFloat64(ctx, v.number);
    if (v.type == daiui::Value::STRING) return JS_NewString(ctx, v.text.c_str());
    return JS_UNDEFINED;
}

JSValue take_actions(JSContext *ctx, const std::string &layer) {
    JSValue out = JS_NewArray(ctx);
    std::vector<daiui::Action> *inbox = host_of(ctx).inbox;
    if (!inbox) return out;
    uint32_t count = 0;
    for (size_t i = 0; i < inbox->size();) {
        const daiui::Action &a = (*inbox)[i];
        if (a.layer != layer) { ++i; continue; }
        JSValue entry = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, entry, "id", JS_NewString(ctx, a.id.c_str()));
        JS_SetPropertyStr(ctx, entry, "action", JS_NewString(ctx, a.kind.c_str()));
        JS_SetPropertyStr(ctx, entry, "value", js_of(ctx, a.value));
        JS_SetPropertyUint32(ctx, out, count++, entry);
        inbox->erase(inbox->begin() + (long)i);
    }
    return out;
}

// ui.__declare(tree, screen) -> the actions of this root since it was last asked.
JSValue ui_declare(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    const dai_script_ui_host &host = host_of(ctx);
    daiui::Node root;
    if (argc < 1 || !node_of(ctx, argv[0], 0, &root))
        return JS_ThrowTypeError(ctx, "ui.show: a tree of plain data is expected (no functions)");
    const std::string screen = argc > 1 && JS_IsString(argv[1]) ? str(ctx, argv[1]) : std::string();
    if (!screen.empty() && host.screen && !host.screen(screen))
        return JS_ThrowReferenceError(ctx, "ui.show: no node '%s' with screen.enabled", screen.c_str());
    std::string error;
    if (host.context && !host.context->declare(root, screen, &error))
        return JS_ThrowTypeError(ctx, "%s", error.c_str());
    return take_actions(ctx, root.string("id"));
}

JSValue ui_viewport(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    const std::string screen = argc > 0 && JS_IsString(argv[0]) ? str(ctx, argv[0]) : std::string();
    float width = 1920, height = 1080;
    if (host_of(ctx).context) host_of(ctx).context->view_units(screen, &width, &height);
    JSValue out = JS_NewArray(ctx);
    JS_SetPropertyUint32(ctx, out, 0, JS_NewFloat64(ctx, width));
    JS_SetPropertyUint32(ctx, out, 1, JS_NewFloat64(ctx, height));
    return out;
}

JSValue ui_text_width(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    const std::string text = argc > 0 ? str(ctx, argv[0]) : std::string();
    const float size = argc > 1 ? (float)num(ctx, argv[1], 24) : 24.0f;
    daiui::Context *context = host_of(ctx).context;
    return JS_NewFloat64(ctx, context ? context->text_width(text, size) : 0.0);
}

JSValue ui_focus(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    daiui::Context *context = host_of(ctx).context;
    return JS_NewBool(ctx, context && argc > 0 && context->focus(str(ctx, argv[0])));
}

JSValue ui_forget(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    daiui::Context *context = host_of(ctx).context;
    if (context && argc > 0) context->forget_focus(str(ctx, argv[0]));
    return JS_UNDEFINED;
}

// ui.tr("@key", {count: 3}) for words a script puts together itself.
JSValue ui_tr(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    std::string key = argc > 0 ? str(ctx, argv[0]) : std::string();
    if (!key.empty() && key[0] != '@') key.insert(0, "@");
    daiui::Value args;
    if (argc > 1 && !value_of(ctx, argv[1], 0, &args))
        return JS_ThrowTypeError(ctx, "ui.tr: the placeholders must be plain data");
    daiui::Context *context = host_of(ctx).context;
    return JS_NewString(ctx, (context ? context->words(key, &args) : key).c_str());
}

const JSCFunctionListEntry FUNCTIONS[] = {
    JS_CFUNC_DEF("tr", 2, ui_tr),
    JS_CFUNC_DEF("forget", 1, ui_forget),
    JS_CFUNC_DEF("__declare", 2, ui_declare),
    JS_CFUNC_DEF("viewport", 1, ui_viewport),
    JS_CFUNC_DEF("textWidth", 2, ui_text_width),
    JS_CFUNC_DEF("focus", 1, ui_focus),
};

}  // namespace

void dai_script_bind_ui(dai_script *s, const dai_script_ui_host &host) {
    if (!s) return;
    s->ui = host;
    JSValue global = JS_GetGlobalObject(s->ctx);
    JSValue ui = JS_NewObject(s->ctx);
    JS_SetPropertyFunctionList(s->ctx, ui, FUNCTIONS, (int)(sizeof(FUNCTIONS) / sizeof(FUNCTIONS[0])));
    JS_SetPropertyStr(s->ctx, global, "ui", ui);
    JS_FreeValue(s->ctx, global);
}
