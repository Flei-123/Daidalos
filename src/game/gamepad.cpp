// Shaping of raw gamepad readings, the same for every platform.
#include "gamepad.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float STICK_DEAD_ZONE = 0.18f;       // worn sticks rest up to about here
const float TRIGGER_DEAD_ZONE = 0.1f;
const float TRIGGER_AS_BUTTON = 0.5f;
// Steps per unit: coarser than sensor noise, so a resting pad records nothing.
const float STEPS = 64.0f;

float rounded(float v) { return std::round(v * STEPS) / STEPS; }

// Radial, so that a diagonal is no faster than straight ahead and the circle
// keeps its direction.
void shape_stick(float x, float y, float *out_x, float *out_y) {
    const float length = std::sqrt(x * x + y * y);
    if (length <= STICK_DEAD_ZONE) {
        *out_x = *out_y = 0;
        return;
    }
    const float scale = std::min(1.0f, (length - STICK_DEAD_ZONE) / (1.0f - STICK_DEAD_ZONE)) / length;
    *out_x = rounded(x * scale);
    *out_y = rounded(y * scale);
}

float shape_trigger(float v) {
    return v <= TRIGGER_DEAD_ZONE ? 0 : rounded(std::min(1.0f, (v - TRIGGER_DEAD_ZONE) / (1.0f - TRIGGER_DEAD_ZONE)));
}

}  // namespace

const char *const PAD_BUTTON_NAMES[PAD_BUTTON_COUNT] = {
    "pad-a", "pad-b", "pad-x", "pad-y", "pad-lb", "pad-rb", "pad-back", "pad-start",
    "pad-ls", "pad-rs", "pad-up", "pad-down", "pad-left", "pad-right", "pad-lt", "pad-rt"
};

PadState shape_pad(const PadState &raw) {
    PadState out;
    if (!raw.connected) return out;
    out.connected = true;
    out.buttons = raw.buttons & ~((1u << PAD_LT) | (1u << PAD_RT));
    shape_stick(raw.axes[PAD_LX], raw.axes[PAD_LY], &out.axes[PAD_LX], &out.axes[PAD_LY]);
    shape_stick(raw.axes[PAD_RX], raw.axes[PAD_RY], &out.axes[PAD_RX], &out.axes[PAD_RY]);
    out.axes[PAD_LEFT_TRIGGER] = shape_trigger(raw.axes[PAD_LEFT_TRIGGER]);
    out.axes[PAD_RIGHT_TRIGGER] = shape_trigger(raw.axes[PAD_RIGHT_TRIGGER]);
    if (out.axes[PAD_LEFT_TRIGGER] > TRIGGER_AS_BUTTON) out.buttons |= 1u << PAD_LT;
    if (out.axes[PAD_RIGHT_TRIGGER] > TRIGGER_AS_BUTTON) out.buttons |= 1u << PAD_RT;
    return out;
}

}  // namespace daigame
