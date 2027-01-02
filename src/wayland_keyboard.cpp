#include "wayland_keyboard.hpp"

#include <xkbcommon/xkbcommon.h>

#include <cstring>

namespace {
// Wayland carries evdev numbers; XKB keymaps count from the X11 minimum of 8.
constexpr uint32_t XKB_EVDEV_OFFSET = 8;
}

bool WaylandKeyboard::load(const char *text, size_t size) {
    if (!text || !size) return false;
    // The compositor's text is complete in itself. With default includes the context cannot even be
    // created on a system without /usr/share/X11/xkb (OrientOS).
    if (!context) context = xkb_context_new(XKB_CONTEXT_NO_DEFAULT_INCLUDES);
    if (!context) return false;
    xkb_keymap *next = xkb_keymap_new_from_buffer(context, text, strnlen(text, size),
                                                  XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (!next) return false;
    xkb_state *next_state = xkb_state_new(next);
    if (!next_state) { xkb_keymap_unref(next); return false; }
    if (state) xkb_state_unref(state);
    if (keymap) xkb_keymap_unref(keymap);
    keymap = next;
    state = next_state;
    return true;
}

uint32_t WaylandKeyboard::keysym(uint32_t evdev_code) const {
    if (!state) return 0;
    const xkb_keycode_t code = evdev_code + XKB_EVDEV_OFFSET;
    const xkb_layout_index_t layout = xkb_state_key_get_layout(state, code);
    const xkb_keysym_t *syms = nullptr;
    // Level 0, so that shift does not turn a held W into a different key.
    return xkb_keymap_key_get_syms_by_level(keymap, code, layout, 0, &syms) > 0 ? syms[0] : 0;
}

uint32_t WaylandKeyboard::character(uint32_t evdev_code) const {
    return state ? xkb_state_key_get_utf32(state, evdev_code + XKB_EVDEV_OFFSET) : 0;
}

void WaylandKeyboard::modifiers(uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t layout) {
    if (state) xkb_state_update_mask(state, depressed, latched, locked, 0, 0, layout);
}

void WaylandKeyboard::release() {
    if (state) xkb_state_unref(state);
    if (keymap) xkb_keymap_unref(keymap);
    if (context) xkb_context_unref(context);
    state = nullptr;
    keymap = nullptr;
    context = nullptr;
}
