// The script object as the src/dai_script*.cpp files share it.
#ifndef DAI_SCRIPT_INTERNAL_HPP
#define DAI_SCRIPT_INTERNAL_HPP

#include "dai_script.h"
#include "dai_script_ui.h"
#include "creature/creature.hpp"

extern "C" {
#include "quickjs.h"
}

#include <string>
#include <unordered_map>
#include <vector>

struct dai_script {
    JSRuntime *rt = nullptr;
    JSContext *ctx = nullptr;
    dai_script_ui_host ui;
    dai_script_node_host nodes{};
    dai_script_play_host play{};
    int has_play = 0;
    int has_nodes = 0;
    dai_script_anim_host anim{};
    int has_anim = 0;
    dai_script_editor_host editor{};
    int has_editor = 0;
    dai_script_audio_host audio{};
    int has_audio = 0;
    dai_script_voice_host voice{};
    int has_voice = 0;
    dai_script_fx_host fx{};
    int has_fx = 0;
    dai_script_include_host inc{};
    int has_include = 0;
    std::vector<std::string> included;
    dai_script_store_host store{};
    int has_store = 0;
    dai_script_game_host game{};
    dai_script_cad_host cad{};
    daicreature::Memory creatures;
    std::unordered_map<const char *, JSAtom> names;   // see atom_of
    std::string last_path;
    uint32_t errors = 0;
};

inline dai_script *self_of(JSContext *ctx) { return (dai_script *)JS_GetContextOpaque(ctx); }

// The atom of a property name that is read or written every tick: hashing the
// text each time costs more than the access. `literal` is told apart by its
// address, so it must be a string literal.
inline JSAtom atom_of(JSContext *ctx, const char *literal) {
    JSAtom &atom = self_of(ctx)->names[literal];
    if (atom == JS_ATOM_NULL) atom = JS_NewAtom(ctx, literal);
    return atom;
}

inline double num(JSContext *ctx, JSValueConst v, double def = 0.0) {
    double d = def;
    if (JS_ToFloat64(ctx, &d, v) < 0) return def;
    return d;
}

inline std::string str(JSContext *ctx, JSValueConst v) {
    const char *c = JS_ToCString(ctx, v);
    std::string out = c ? c : "";
    if (c) JS_FreeCString(ctx, c);
    return out;
}

// dai_script_creatures.cpp: kit.sees, kit.goTo, kit.enemy and what belongs to them.
void install_creatures(JSContext *ctx, JSValue global);

// dai_script_kit.cpp: `__kitParts` and `__kitLoad`, what include/kit/loader.inl calls.
void install_kit(JSContext *ctx, JSValue global);

#endif
