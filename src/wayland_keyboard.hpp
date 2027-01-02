// What a Wayland keyboard sends, turned into the engine's key codes (dai_key).
#ifndef DAI_WAYLAND_KEYBOARD_HPP
#define DAI_WAYLAND_KEYBOARD_HPP

#include <cstddef>
#include <cstdint>

struct xkb_context;
struct xkb_keymap;
struct xkb_state;

struct WaylandKeyboard {
    xkb_context *context = nullptr;
    xkb_keymap *keymap = nullptr;
    xkb_state *state = nullptr;

    // Takes the XKB text the compositor sent; `size` counts the closing zero.
    bool load(const char *text, size_t size);
    // The key code of a physical key (evdev number) without any modifier, 0 if unknown.
    uint32_t keysym(uint32_t evdev_code) const;
    // The character the key types with the current modifiers, 0 if none.
    uint32_t character(uint32_t evdev_code) const;
    void modifiers(uint32_t depressed, uint32_t latched, uint32_t locked, uint32_t layout);
    void release();
};

#endif
