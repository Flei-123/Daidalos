// The native half of the lazy kit: which names each part defines, and compiling a part when
// include/kit/loader.inl asks for it.
#include "dai_script_compiled.hpp"
#include "dai_script_internal.hpp"
#include "kit_parts.h"

#include <cctype>
#include <cstring>
#include <string>
#include <vector>

namespace {

const size_t PART_COUNT = sizeof(DAI_KIT_PARTS) / sizeof(DAI_KIT_PARTS[0]);

bool is_name_char(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

// `var short = kit.name = {}` defines kit.name as much as `kit.name = ...` does.
const char *past_alias(const char *line) {
    if (std::strncmp(line, "var ", 4) != 0) return line;
    const char *at = line + 4;
    while (is_name_char(*at) || *at == ' ') ++at;
    if (*at != '=') return line;
    ++at;
    while (*at == ' ') ++at;
    return at;
}

// `  kit.name = ...` at the start of a line; `==` is a comparison, not a definition.
std::string defined_name(const char *line) {
    while (*line == ' ') ++line;
    line = past_alias(line);
    if (std::strncmp(line, "kit.", 4) != 0) return {};
    const char *from = line + 4, *to = from;
    while (is_name_char(*to)) ++to;
    const char *after = to;
    while (*after == ' ') ++after;
    if (to == from || after[0] != '=' || after[1] == '=') return {};
    return std::string(from, to);
}

std::vector<std::string> names_of(const char *source) {
    std::vector<std::string> names;
    for (const char *line = source; line; line = std::strchr(line, '\n')) {
        if (*line == '\n') ++line;
        std::string name = defined_name(line);
        if (!name.empty()) names.push_back(std::move(name));
    }
    return names;
}

// Scanned once per process; every script reads the same table.
const std::vector<std::vector<std::string>> &part_names() {
    static const std::vector<std::vector<std::string>> all = [] {
        std::vector<std::vector<std::string>> out;
        for (const dai_kit_part &part : DAI_KIT_PARTS) out.push_back(names_of(part.source));
        return out;
    }();
    return all;
}

JSValue js_kit_parts(JSContext *ctx, JSValueConst, int, JSValueConst *) {
    JSValue parts = JS_NewArray(ctx);
    for (size_t i = 0; i < PART_COUNT; ++i) {
        JSValue names = JS_NewArray(ctx);
        const std::vector<std::string> &list = part_names()[i];
        for (size_t k = 0; k < list.size(); ++k)
            JS_SetPropertyUint32(ctx, names, (uint32_t)k, JS_NewString(ctx, list[k].c_str()));
        JS_SetPropertyUint32(ctx, parts, (uint32_t)i, names);
    }
    return parts;
}

CompiledSource *compiled_parts() {
    static CompiledSource *const all = [] {
        CompiledSource *out = new CompiledSource[PART_COUNT];       // lives as long as the process
        for (size_t i = 0; i < PART_COUNT; ++i) {
            out[i].source = DAI_KIT_PARTS[i].source;
            out[i].name = DAI_KIT_PARTS[i].file;
        }
        return out;
    }();
    return all;
}

JSValue js_kit_load(JSContext *ctx, JSValueConst, int argc, JSValueConst *argv) {
    int32_t index = -1;
    if (argc < 1 || JS_ToInt32(ctx, &index, argv[0]) || index < 0 || (size_t)index >= PART_COUNT)
        return JS_ThrowRangeError(ctx, "no such kit part");
    return eval_compiled(ctx, compiled_parts()[index]);
}

} // namespace

void install_kit(JSContext *ctx, JSValue global) {
    JS_SetPropertyStr(ctx, global, "__kitParts", JS_NewCFunction(ctx, js_kit_parts, "__kitParts", 0));
    JS_SetPropertyStr(ctx, global, "__kitLoad", JS_NewCFunction(ctx, js_kit_load, "__kitLoad", 1));
}
