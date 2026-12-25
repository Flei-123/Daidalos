// XInput: the translation (everywhere, for tests) and the reader (Windows).
#include "gamepad.hpp"

#ifdef _WIN32
#include <initializer_list>
#include <windows.h>
#endif

namespace daigame {
namespace {

struct Bit { uint16_t xinput; PadButton button; };
const Bit BITS[] = {
    { 0x0001, PAD_UP },    { 0x0002, PAD_DOWN },  { 0x0004, PAD_LEFT }, { 0x0008, PAD_RIGHT },
    { 0x0010, PAD_START }, { 0x0020, PAD_BACK },  { 0x0040, PAD_LS },   { 0x0080, PAD_RS },
    { 0x0100, PAD_LB },    { 0x0200, PAD_RB },    { 0x1000, PAD_A },    { 0x2000, PAD_B },
    { 0x4000, PAD_X },     { 0x8000, PAD_Y },
};

float stick(int16_t v) { return v < 0 ? v / 32768.0f : v / 32767.0f; }

}  // namespace

PadState pad_from_xinput(const XInputPad &pad) {
    PadState out;
    out.connected = true;
    for (const Bit &bit : BITS)
        if (pad.buttons & bit.xinput) out.buttons |= 1u << bit.button;
    out.axes[PAD_LX] = stick(pad.lx);
    out.axes[PAD_LY] = -stick(pad.ly);          // XInput counts up as positive
    out.axes[PAD_RX] = stick(pad.rx);
    out.axes[PAD_RY] = -stick(pad.ry);
    out.axes[PAD_LEFT_TRIGGER] = pad.left_trigger / 255.0f;
    out.axes[PAD_RIGHT_TRIGGER] = pad.right_trigger / 255.0f;
    return out;
}

#ifdef _WIN32
namespace {

struct XInputStateRecord { DWORD packet; XInputPad pad; };
typedef DWORD (WINAPI *GetState)(DWORD, XInputStateRecord *);
const DWORD SLOTS = 4;
// Asking an empty slot costs milliseconds, so only look for new pads now and then.
const int TICKS_BETWEEN_SEARCHES = 60;

// Loaded at run time: the game starts without the DLL and needs no import library.
GetState find_get_state() {
    for (const char *name : { "xinput1_4.dll", "xinput9_1_0.dll", "xinput1_3.dll" })
        if (HMODULE dll = LoadLibraryA(name)) return (GetState)GetProcAddress(dll, "XInputGetState");
    return nullptr;
}

}  // namespace

bool poll_gamepad(PadState *raw) {
    static const GetState get_state = find_get_state();
    static int slot = -1, wait = 0;
    XInputStateRecord record{};
    if (slot >= 0 && get_state(slot, &record) != ERROR_SUCCESS) slot = -1;
    if (slot < 0 && get_state && --wait <= 0) {
        wait = TICKS_BETWEEN_SEARCHES;
        for (DWORD i = 0; i < SLOTS && slot < 0; ++i)
            if (get_state(i, &record) == ERROR_SUCCESS) slot = (int)i;
    }
    *raw = slot >= 0 ? pad_from_xinput(record.pad) : PadState();
    return raw->connected;
}
#endif

}  // namespace daigame
