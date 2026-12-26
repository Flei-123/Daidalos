// Dead zones and the translation of XInput and evdev readings, fed by hand: no
// pad is plugged into a build machine.
#include "gamepad.hpp"

#include <cmath>
#include <cstdio>

#ifdef __linux__
#include <linux/input.h>
#endif

using namespace daigame;

namespace {

int passed = 0, failed = 0;

void check(bool ok, const char *what) {
    if (ok) { ++passed; return; }
    ++failed;
    std::printf("  FAIL %s\n", what);
}

bool near(float a, float b) { return std::fabs(a - b) < 0.03f; }
bool down(const PadState &s, PadButton b) { return (s.buttons >> b) & 1u; }

PadState stick(float x, float y) {
    PadState raw;
    raw.connected = true;
    raw.axes[PAD_LX] = x;
    raw.axes[PAD_LY] = y;
    return shape_pad(raw);
}

void dead_zones() {
    check(stick(0.12f, -0.1f).axes[PAD_LX] == 0 && stick(0.12f, -0.1f).axes[PAD_LY] == 0,
          "a resting stick reads exactly zero");
    check(near(stick(1, 0).axes[PAD_LX], 1), "a full tilt stays full");
    check(near(stick(0.59f, 0).axes[PAD_LX], 0.5f), "half way past the dead zone is half");
    const PadState corner = stick(1, 1);
    check(near(std::hypot(corner.axes[PAD_LX], corner.axes[PAD_LY]), 1), "a corner is no faster than straight");
    PadState raw;
    raw.connected = true;
    raw.axes[PAD_LEFT_TRIGGER] = 0.05f;
    raw.axes[PAD_RIGHT_TRIGGER] = 0.9f;
    const PadState triggers = shape_pad(raw);
    check(triggers.axes[PAD_LEFT_TRIGGER] == 0 && !down(triggers, PAD_LT), "a touched trigger is off");
    check(triggers.axes[PAD_RIGHT_TRIGGER] > 0.8f && down(triggers, PAD_RT), "a pulled trigger is a button too");
    raw.connected = false;
    raw.buttons = 1u << PAD_A;
    check(shape_pad(raw).buttons == 0 && shape_pad(raw).axes[PAD_RIGHT_TRIGGER] == 0,
          "an unplugged pad holds nothing");
}

void xinput() {
    const PadState s = pad_from_xinput(XInputPad{ 0x1000 | 0x0001 | 0x4000, 255, 0, 32767, 32767, -32768, 0 });
    check(down(s, PAD_A) && down(s, PAD_X) && down(s, PAD_UP) && !down(s, PAD_B), "XInput buttons");
    check(near(s.axes[PAD_LX], 1) && near(s.axes[PAD_LY], -1), "XInput up is negative here");
    check(near(s.axes[PAD_RX], -1) && near(s.axes[PAD_LEFT_TRIGGER], 1), "XInput right stick and trigger");
}

#ifdef __linux__
void evdev() {
    PadState s;
    apply_evdev(&s, EV_KEY, BTN_A, 1, 0, 0);
    apply_evdev(&s, EV_KEY, BTN_X, 1, 0, 0);
    apply_evdev(&s, EV_ABS, ABS_X, 32767, -32768, 32767);
    apply_evdev(&s, EV_ABS, ABS_Y, -32768, -32768, 32767);
    apply_evdev(&s, EV_ABS, ABS_RZ, 1023, 0, 1023);
    apply_evdev(&s, EV_ABS, ABS_HAT0X, -1, -1, 1);
    check(down(s, PAD_A) && down(s, PAD_X) && down(s, PAD_LEFT), "evdev buttons and the hat");
    check(near(s.axes[PAD_LX], 1) && near(s.axes[PAD_LY], -1), "evdev stick range");
    check(near(s.axes[PAD_RIGHT_TRIGGER], 1), "evdev trigger range");
    apply_evdev(&s, EV_KEY, BTN_A, 0, 0, 0);
    apply_evdev(&s, EV_ABS, ABS_HAT0X, 0, -1, 1);
    check(!down(s, PAD_A) && !down(s, PAD_LEFT), "evdev release");
}
#endif

}  // namespace

int main() {
    dead_zones();
    xinput();
#ifdef __linux__
    evdev();
#endif
    std::printf("%d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
}
