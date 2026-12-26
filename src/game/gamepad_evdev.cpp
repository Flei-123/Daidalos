// Linux evdev: the reader of /dev/input/event* and its translation. The layout is
// that of the kernel's Xbox driver (xpad), which most pads imitate.
#include "gamepad.hpp"

#ifdef __linux__
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#if !defined(_WIN32)
namespace daigame {

#ifdef __linux__
namespace {

struct Key { uint16_t code; PadButton button; };
// xpad sends BTN_X (= BTN_NORTH) for the left face button and BTN_Y
// (= BTN_WEST) for the upper one: the letters count, not the compass names.
const Key KEYS[] = {
    { BTN_A, PAD_A },          { BTN_B, PAD_B },            { BTN_X, PAD_X },
    { BTN_Y, PAD_Y },          { BTN_TL, PAD_LB },          { BTN_TR, PAD_RB },
    { BTN_SELECT, PAD_BACK },  { BTN_START, PAD_START },    { BTN_THUMBL, PAD_LS },
    { BTN_THUMBR, PAD_RS },    { BTN_DPAD_UP, PAD_UP },     { BTN_DPAD_DOWN, PAD_DOWN },
    { BTN_DPAD_LEFT, PAD_LEFT }, { BTN_DPAD_RIGHT, PAD_RIGHT },
};

void set_button(PadState *state, PadButton button, bool down) {
    if (down) state->buttons |= 1u << button;
    else state->buttons &= ~(1u << button);
}

void apply_absolute(PadState *raw, uint16_t code, int32_t value, int32_t low, int32_t high) {
    if (code == ABS_HAT0X) {
        set_button(raw, PAD_LEFT, value < 0);
        set_button(raw, PAD_RIGHT, value > 0);
        return;
    }
    if (code == ABS_HAT0Y) {
        set_button(raw, PAD_UP, value < 0);
        set_button(raw, PAD_DOWN, value > 0);
        return;
    }
    if (high <= low) return;
    const float from_low = (float)(value - low) / (float)(high - low);
    const float centred = from_low * 2.0f - 1.0f;
    if (code == ABS_X) raw->axes[PAD_LX] = centred;
    if (code == ABS_Y) raw->axes[PAD_LY] = centred;
    if (code == ABS_RX) raw->axes[PAD_RX] = centred;
    if (code == ABS_RY) raw->axes[PAD_RY] = centred;
    if (code == ABS_Z) raw->axes[PAD_LEFT_TRIGGER] = from_low;
    if (code == ABS_RZ) raw->axes[PAD_RIGHT_TRIGGER] = from_low;
}

}  // namespace
#endif

void apply_evdev(PadState *raw, uint16_t type, uint16_t code, int32_t value, int32_t low, int32_t high) {
#ifdef __linux__
    if (type == EV_ABS) apply_absolute(raw, code, value, low, high);
    if (type != EV_KEY) return;
    for (const Key &key : KEYS)
        if (key.code == code) set_button(raw, key.button, value != 0);
#else
    (void)raw; (void)type; (void)code; (void)value; (void)low; (void)high;
#endif
}

#ifdef __linux__
namespace {

const int DEVICE_NODES = 32;
const int TICKS_BETWEEN_SEARCHES = 120;

struct Device {
    int fd = -1;
    input_absinfo range[ABS_CNT] = {};
    PadState state;
};

bool is_gamepad(int fd) {
    unsigned long keys[KEY_CNT / (8 * sizeof(unsigned long)) + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) < 0) return false;
    const unsigned bits = 8 * sizeof(unsigned long);
    return (keys[BTN_GAMEPAD / bits] >> (BTN_GAMEPAD % bits)) & 1ul;
}

// Sticks held while the game starts must not wait for their first movement.
void read_current(Device *device) {
    for (int code = 0; code < ABS_CNT; ++code) {
        if (ioctl(device->fd, EVIOCGABS(code), &device->range[code]) < 0) continue;
        const input_absinfo &info = device->range[code];
        apply_evdev(&device->state, EV_ABS, (uint16_t)code, info.value, info.minimum, info.maximum);
    }
}

void search(Device *device) {
    for (int i = 0; i < DEVICE_NODES; ++i) {
        char path[32];
        std::snprintf(path, sizeof(path), "/dev/input/event%d", i);
        const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        if (!is_gamepad(fd)) { close(fd); continue; }
        device->fd = fd;
        device->state = PadState();
        device->state.connected = true;
        read_current(device);
        return;
    }
}

void drain(Device *device) {
    input_event event{};
    ssize_t got;
    while ((got = read(device->fd, &event, sizeof(event))) == (ssize_t)sizeof(event)) {
        const bool axis = event.type == EV_ABS && event.code < ABS_CNT;
        apply_evdev(&device->state, event.type, event.code, event.value,
                    axis ? device->range[event.code].minimum : 0, axis ? device->range[event.code].maximum : 0);
    }
    if (got < 0 && errno == EAGAIN) return;
    close(device->fd);                  // unplugged
    device->fd = -1;
    device->state = PadState();
}

}  // namespace

bool poll_gamepad(PadState *raw) {
    static Device device;
    static int wait = 0;
    if (device.fd < 0 && --wait <= 0) {
        wait = TICKS_BETWEEN_SEARCHES;
        search(&device);
    }
    if (device.fd >= 0) drain(&device);
    *raw = device.state;
    return raw->connected;
}
#else
bool poll_gamepad(PadState *raw) {
    *raw = PadState();
    return false;
}
#endif

}  // namespace daigame
#endif
