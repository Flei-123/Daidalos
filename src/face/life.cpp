#include "life.hpp"

#include <algorithm>
#include <cmath>

namespace daiface {
namespace {

// One blink in every stretch of BLINK_EVERY, somewhere in its middle half: two of
// them are 2 to 6 seconds apart, and no blink needs to know the one before.
const double BLINK_EVERY = 4.0, CLOSING = 0.07, CLOSED = 0.04, OPENING = 0.16;
const double DOUBLE_BLINK = 0.12, DOUBLE_AFTER = 0.34;      // how often, and seconds later
const double GLANCE_EVERY = 1.1, GLANCE_TIME = 0.045;       // the eyes jump, they do not glide
const float  GLANCE_YAW = 2.6f, GLANCE_PITCH = 1.4f;
const double BREATH_TIME = 4.4, BREATH_IN = 0.42;           // the share of a breath that goes in
const float  SWAY = 1.1f;

uint32_t scrambled(uint32_t v) {
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    v = (v ^ (v >> 16)) * 0x45d9f3bu;
    return v ^ (v >> 16);
}

// 0..1, another one for every seed, slot and purpose
float chance(uint32_t seed, int64_t slot, uint32_t purpose) {
    return (float)(scrambled(seed * 2654435761u ^ scrambled((uint32_t)slot * 31u + purpose)) & 0xFFFFFFu) / 16777216.0f;
}

double smooth(double t) {
    t = std::min(std::max(t, 0.0), 1.0);
    return t * t * (3 - 2 * t);
}

double lid(double since) {
    if (since < 0 || since > CLOSING + CLOSED + OPENING) return 0;
    if (since < CLOSING) return smooth(since / CLOSING);
    return since < CLOSING + CLOSED ? 1 : 1 - smooth((since - CLOSING - CLOSED) / OPENING);
}

double blink_at(uint32_t seed, double seconds) {
    const int64_t slot = (int64_t)std::floor(seconds / BLINK_EVERY);
    const double start = ((double)slot + 0.25 + 0.5 * chance(seed, slot, 1)) * BLINK_EVERY;
    const double once = lid(seconds - start);
    return chance(seed, slot, 2) < DOUBLE_BLINK ? std::max(once, lid(seconds - start - DOUBLE_AFTER)) : once;
}

float glance_at(uint32_t seed, double seconds, uint32_t purpose) {
    const double at = seconds / GLANCE_EVERY;
    const int64_t slot = (int64_t)std::floor(at);
    const auto rest = [&](int64_t s) { return chance(seed, s, purpose) * 2 - 1; };
    // the jump comes at another moment of every stretch
    const double jump = ((double)slot + 0.8 * chance(seed, slot, purpose + 1)) * GLANCE_EVERY;
    const float t = (float)smooth((seconds - jump) / GLANCE_TIME);
    return rest(slot - 1) * (1 - t) + rest(slot) * t;
}

// Slow, never the same twice, about -1..1
float drift(uint32_t seed, double seconds, uint32_t purpose) {
    const double turn = 6.283185307179586 * chance(seed, 0, purpose);
    return (float)(0.6 * std::sin(seconds * 0.53 + turn) + 0.3 * std::sin(seconds * 1.17 + 2.3 * turn) + 0.1 * std::sin(seconds * 2.9 + 4.1 * turn));
}

double breath_at(uint32_t seed, double seconds) {
    const double breaths = seconds / (BREATH_TIME * (0.85 + 0.3 * chance(seed, 0, 20))) + chance(seed, 0, 21);
    const double u = breaths - std::floor(breaths);
    return u < BREATH_IN ? smooth(u / BREATH_IN) : 1 - smooth((u - BREATH_IN) / (0.85 - BREATH_IN));
}

}  // namespace

Life life_at(uint32_t seed, double seconds) {
    Life out;
    out.blink = (float)blink_at(seed, seconds);
    out.eye_yaw = GLANCE_YAW * glance_at(seed, seconds, 3);
    out.eye_pitch = GLANCE_PITCH * glance_at(seed, seconds, 5);
    out.breath = (float)breath_at(seed, seconds);
    out.head_yaw = SWAY * drift(seed, seconds, 7);
    out.head_pitch = 0.6f * SWAY * drift(seed, seconds, 8);
    out.head_roll = 0.5f * SWAY * drift(seed, seconds, 9);
    return out;
}

}  // namespace daiface
