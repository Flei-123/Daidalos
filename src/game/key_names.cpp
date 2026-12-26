#include "key_names.hpp"

#include "gamepad.hpp"

#include "dai_input.h"
#include "dai_render.h"

#include <cstring>
#include <string>

namespace daigame {
namespace {

struct Named { const char *name; uint32_t first, second; };

const Named NAMES[] = {
    { "space", DAI_KEY_SPACE, 0 },     { "enter", DAI_KEY_RETURN, 0 },
    { "return", DAI_KEY_RETURN, 0 },   { "escape", DAI_KEY_ESCAPE, 0 },
    { "esc", DAI_KEY_ESCAPE, 0 },      { "tab", DAI_KEY_TAB, 0 },
    { "left", DAI_KEY_LEFT, 0 },       { "right", DAI_KEY_RIGHT, 0 },
    { "up", DAI_KEY_UP, 0 },           { "down", DAI_KEY_DOWN, 0 },
    { "shift", DAI_KEY_SHIFT_L, DAI_KEY_SHIFT_R },
    { "ctrl", DAI_KEY_CTRL_L, DAI_KEY_CTRL_R },
    { "control", DAI_KEY_CTRL_L, DAI_KEY_CTRL_R },
    { "alt", DAI_KEY_ALT_L, DAI_KEY_ALT_R },
};

const struct { const char *key, *pad; } PAD_ALIASES[] = {
    { "space", "pad-a" },   { "enter", "pad-a" },     { "return", "pad-a" },
    { "e", "pad-x" },       { "shift", "pad-lb" },    { "c", "pad-b" },
    { "escape", "pad-start" }, { "esc", "pad-start" },
    { "up", "pad-up" },     { "down", "pad-down" },   { "left", "pad-left" }, { "right", "pad-right" },
};

char lower(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

}  // namespace

int key_codes(const char *name, uint32_t out[2]) {
    if (!name || !*name) return 0;
    // Every window backend stores a letter key as its lower case code point;
    // asking for 'W' never matches.
    if (!name[1]) {
        out[0] = (uint32_t)(unsigned char)lower(name[0]);
        return 1;
    }
    std::string wanted(name);
    for (char &c : wanted) c = lower(c);
    for (int i = 0; i < PAD_BUTTON_COUNT; ++i) {
        if (wanted != PAD_BUTTON_NAMES[i]) continue;
        out[0] = DAI_SRC_PAD(i);
        return 1;
    }
    for (const Named &k : NAMES) {
        if (wanted != k.name) continue;
        out[0] = k.first;
        out[1] = k.second;
        return k.second ? 2 : 1;
    }
    return 0;
}

const char *pad_alias(const char *name) {
    if (!name) return nullptr;
    std::string wanted(name);
    for (char &c : wanted) c = lower(c);
    for (const auto &alias : PAD_ALIASES)
        if (wanted == alias.key) return alias.pad;
    return nullptr;
}

}  // namespace daigame
