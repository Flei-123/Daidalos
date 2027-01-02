// The Wayland backend gets physical key numbers and must answer in the engine's
// key codes. Loads real XKB keymaps as text, the way a compositor sends them.
//
//   ./build/test_wayland_keyboard

#include "dai_render.h"
#include "env.hpp"
#include "wayland_keyboard.hpp"
#include "window_key_table.hpp"

#include <linux/input-event-codes.h>
#include <xkbcommon/xkbcommon.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

int passed = 0, failed = 0;

void check(const char *what, uint32_t got, uint32_t want) {
    if (got == want) { ++passed; return; }
    std::printf("  FAILED %s: 0x%X, expected 0x%X\n", what, got, want);
    ++failed;
}

// Every place libxkbcommon looks for keyboard data.
const char *const XKB_DATA_VARS[] = { "XKB_CONFIG_ROOT", "XKB_CONFIG_EXTRA_PATH", "XDG_CONFIG_HOME" };

// Compiles the text first, then loads it on a "system" without any keyboard data, as on OrientOS.
bool load(WaylandKeyboard &keyboard, const char *layout) {
    xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    const xkb_rule_names names = { "evdev", "pc105", layout, "", "" };
    xkb_keymap *keymap = context ? xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS) : nullptr;
    char *text = keymap ? xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1) : nullptr;
    for (const char *name : XKB_DATA_VARS) set_env(name, "/nonexistent");
    const bool ok = text && keyboard.load(text, std::strlen(text) + 1);
    for (const char *name : XKB_DATA_VARS) unset_env(name);
    std::free(text);
    if (keymap) xkb_keymap_unref(keymap);
    if (context) xkb_context_unref(context);
    return ok;
}

void check_us(WaylandKeyboard &k) {
    check("W", k.keysym(KEY_W), DAI_KEY_W);
    check("A", k.keysym(KEY_A), DAI_KEY_A);
    check("S", k.keysym(KEY_S), DAI_KEY_S);
    check("D", k.keysym(KEY_D), DAI_KEY_D);
    check("up", k.keysym(KEY_UP), DAI_KEY_UP);
    check("down", k.keysym(KEY_DOWN), DAI_KEY_DOWN);
    check("left", k.keysym(KEY_LEFT), DAI_KEY_LEFT);
    check("right", k.keysym(KEY_RIGHT), DAI_KEY_RIGHT);
    check("space", k.keysym(KEY_SPACE), DAI_KEY_SPACE);
    check("enter", k.keysym(KEY_ENTER), DAI_KEY_RETURN);
    check("escape", k.keysym(KEY_ESC), DAI_KEY_ESCAPE);
    check("left shift", k.keysym(KEY_LEFTSHIFT), DAI_KEY_SHIFT_L);

    k.modifiers(1u << 0, 0, 0, 0);               // shift held
    check("shifted W stays W", k.keysym(KEY_W), DAI_KEY_W);
    check("shifted W types W", k.character(KEY_W), 'W');
    k.modifiers(0, 0, 0, 0);
}

void check_table(WaylandKeyboard &k) {
    KeyTable table;
    table.set(k.keysym(KEY_UP), true);
    check("up is held", table.down(DAI_KEY_UP), 1);
    check("down is not", table.down(DAI_KEY_DOWN), 0);
    check("W is not", table.down(DAI_KEY_W), 0);
    table.set(k.keysym(KEY_UP), false);
    check("up released", table.down(DAI_KEY_UP), 0);
}

} // namespace

int main() {
    WaylandKeyboard keyboard;
    check("no keymap, no key", keyboard.keysym(KEY_W), 0);
    if (!load(keyboard, "us")) { std::printf("FAILED: no us keymap\n0 passed, 1 failed\n"); return 1; }
    check_us(keyboard);
    check_table(keyboard);
    // The German layout swaps Y and Z: the keymap decides, not the physical key.
    check("de keymap loads", load(keyboard, "de"), 1);
    check("de: physical Y is Z", keyboard.keysym(KEY_Y), DAI_KEY_Z);
    keyboard.release();
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
