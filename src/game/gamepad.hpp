// One gamepad as the game sees it, and the platform readers that fill it
// (XInput on Windows, evdev on Linux). Nothing here touches the running game.
#ifndef DAI_GAME_GAMEPAD_HPP
#define DAI_GAME_GAMEPAD_HPP

#include <cstdint>

namespace daigame {

// Order of the bits in PadState::buttons and of PAD_BUTTON_NAMES.
enum PadButton {
    PAD_A, PAD_B, PAD_X, PAD_Y, PAD_LB, PAD_RB, PAD_BACK, PAD_START, PAD_LS, PAD_RS,
    PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT, PAD_LT, PAD_RT, PAD_BUTTON_COUNT
};
extern const char *const PAD_BUTTON_NAMES[PAD_BUTTON_COUNT];    // "pad-a" ...

enum PadAxis { PAD_LX, PAD_LY, PAD_RX, PAD_RY, PAD_LEFT_TRIGGER, PAD_RIGHT_TRIGGER, PAD_AXIS_COUNT };

// Sticks -1..1 with right and DOWN positive (as in a browser), triggers 0..1.
struct PadState {
    bool connected = false;
    uint32_t buttons = 0;
    float axes[PAD_AXIS_COUNT] = { 0 };
};

// Dead zones, rounding, and the triggers as buttons: raw readings become what
// the game records.
PadState shape_pad(const PadState &raw);

// The first pad plugged in; false and a cleared state without one. Call once
// per tick: it also notices pads coming and going.
bool poll_gamepad(PadState *raw);

// The layout of XINPUT_GAMEPAD, so its translation is testable without Windows.
struct XInputPad {
    uint16_t buttons;
    uint8_t left_trigger, right_trigger;
    int16_t lx, ly, rx, ry;
};
PadState pad_from_xinput(const XInputPad &pad);

// One evdev event (linux/input.h numbers) applied to a state. `low`/`high` are
// the range the device reports for an absolute axis.
void apply_evdev(PadState *raw, uint16_t type, uint16_t code, int32_t value, int32_t low, int32_t high);

}  // namespace daigame

#endif
