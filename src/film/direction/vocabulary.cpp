#include "vocabulary.hpp"

#include <cstddef>

namespace daifilm {
namespace direction {
namespace {

// Picture heights for a 1.75 m person: full 2.2 m, wide 3.5 m, medium 0.9 m,
// close 0.45 m, detail under 0.2 m. Blur stays restrained on purpose.
const SizeRule SIZES[] = {
    { "extreme_wide", 6.0f, 6.0f, 0, 24, 0 },  { "wide", 2.0f, 3.0f, 0, 28, 0 },
    { "full", 1.25f, 1.35f, 0, 35, 0 },        { "medium", 0.52f, 0.9f, 2.2f, 50, 1.5f },
    { "close", 0.27f, 0.6f, 1.8f, 75, 2.5f },  { "detail", 0.11f, 0.3f, 1.0f, 90, 3.5f },
};
const char *const HEIGHTS[] = { "low", "knee", "eye", "high", "top", "dutch" };
const char *const MOTIONS[] = { "static", "push", "pull", "pan", "tilt", "track",
                                "orbit", "crane", "handheld", "whip", "reveal", "dolly_zoom" };
const struct { const char *name; float degrees; } ANGLES[] = {
    { "front", 0 },           { "left", 35 },            { "right", -35 },
    { "profile_left", 90 },   { "profile_right", -90 },  { "back_left", 145 },
    { "back_right", -145 },   { "back", 180 },
};
const struct { const char *name; float r, g, b; } COLORS[] = {
    { "warm", 1.0f, 0.80f, 0.60f },    { "neutral", 1.0f, 0.96f, 0.91f },
    { "cool", 0.68f, 0.80f, 1.0f },    { "moon", 0.50f, 0.66f, 1.0f },
};

template <class T, size_t N>
std::string words_of(const T (&list)[N]) {
    std::string out;
    for (size_t i = 0; i < N; ++i) out += std::string(i ? i + 1 == N ? " or " : ", " : "") + list[i].name;
    return out;
}

template <size_t N>
std::string words_of(const char *const (&list)[N]) {
    std::string out;
    for (size_t i = 0; i < N; ++i) out += std::string(i ? i + 1 == N ? " or " : ", " : "") + list[i];
    return out;
}

template <class Enum, size_t N>
bool named(const char *const (&list)[N], const std::string &name, Enum *out) {
    for (size_t i = 0; i < N; ++i)
        if (name == list[i]) { *out = (Enum)i; return true; }
    return false;
}

}  // namespace

const SizeRule &rule_of(Size size) { return SIZES[(int)size]; }

bool size_named(const std::string &name, Size *out) {
    for (size_t i = 0; i < sizeof(SIZES) / sizeof(SIZES[0]); ++i)
        if (name == SIZES[i].name) { *out = (Size)i; return true; }
    return false;
}

bool height_named(const std::string &name, Height *out) { return named(HEIGHTS, name, out); }
bool motion_named(const std::string &name, Motion *out) { return named(MOTIONS, name, out); }

bool angle_named(const std::string &name, float *degrees) {
    for (const auto &a : ANGLES)
        if (name == a.name) { *degrees = a.degrees; return true; }
    return false;
}

bool color_named(const std::string &name, float rgb[3]) {
    for (const auto &c : COLORS)
        if (name == c.name) { rgb[0] = c.r; rgb[1] = c.g; rgb[2] = c.b; return true; }
    return false;
}

std::string size_words() { return words_of(SIZES); }
std::string height_words() { return words_of(HEIGHTS); }
std::string motion_words() { return words_of(MOTIONS); }
std::string angle_words() { return words_of(ANGLES); }

}  // namespace direction
}  // namespace daifilm
