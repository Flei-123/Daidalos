#include "light_string_shape.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <string>

namespace daigame {
namespace {

const float PI = 3.14159265f;
const int SPAN_PIECES = 10;
const int RING_PIECES = 64;
const float LEAST_SPACING = 0.05f;
const size_t MOST_BULBS = 1500;         // of one string: one mesh has to hold them

dai_vec3 mix(dai_vec3 a, dai_vec3 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

float distance(dai_vec3 a, dai_vec3 b) { return std::hypot(b.x - a.x, std::hypot(b.y - a.y, b.z - a.z)); }

std::vector<std::vector<dai_vec3>> parse_runs(const char *text) {
    std::vector<std::vector<dai_vec3>> runs(1);
    for (const char *at = text; *at;) {
        if (*at == ' ') { ++at; continue; }
        if (*at == '|') { ++at; runs.emplace_back(); continue; }
        float v[3];
        int got = 0;
        for (; got < 3; ++got) {
            char *end = nullptr;
            v[got] = std::strtof(at, &end);
            if (end == at) break;
            at = *end == ',' ? end + 1 : end;
        }
        if (got < 3) break;                 // what cannot be read ends the string
        runs.back().push_back({ v[0], v[1], v[2] });
    }
    return runs;
}

// A parabola is what a taut wire looks like to the eye.
std::vector<dai_vec3> hang(const std::vector<dai_vec3> &hooks, float sag) {
    std::vector<dai_vec3> wire;
    for (size_t i = 0; i + 1 < hooks.size(); ++i)
        for (int k = i ? 1 : 0; k <= SPAN_PIECES; ++k) {
            const float t = k / (float)SPAN_PIECES;
            dai_vec3 p = mix(hooks[i], hooks[i + 1], t);
            p.y -= sag * 4 * t * (1 - t);
            wire.push_back(p);
        }
    return wire;
}

std::vector<dai_vec3> ring_of(float radius) {
    std::vector<dai_vec3> wire;
    for (int k = 0; k <= RING_PIECES; ++k) {
        const float a = 2 * PI * k / RING_PIECES;
        wire.push_back({ radius * std::cos(a), radius * std::sin(a), 0 });
    }
    return wire;
}

void place_bulbs(const std::vector<dai_vec3> &wire, float spacing, std::vector<dai_vec3> *bulbs) {
    float due = spacing * 0.5f;
    for (size_t i = 0; i + 1 < wire.size(); ++i) {
        const float length = distance(wire[i], wire[i + 1]);
        for (; due <= length && bulbs->size() < MOST_BULBS; due += spacing)
            bulbs->push_back(mix(wire[i], wire[i + 1], due / length));
        due -= length;
    }
}

}  // namespace

StringShape string_shape(const StringSpec &spec) {
    StringShape shape;
    if (spec.ring > 0) shape.wires.push_back(ring_of(spec.ring));
    for (const std::vector<dai_vec3> &hooks : parse_runs(spec.points))
        if (hooks.size() > 1) shape.wires.push_back(hang(hooks, spec.sag));
    for (const std::vector<dai_vec3> &wire : shape.wires)
        place_bulbs(wire, std::max(spec.spacing, LEAST_SPACING), &shape.bulbs);
    return shape;
}

float bulb_chance(uint32_t node, uint32_t bulb) {
    uint32_t h = node * 2654435761u ^ bulb * 2246822519u;
    h ^= h >> 15;
    h *= 3266489917u;
    h ^= h >> 13;
    return (float)(h & 0xFFFFFFu) / (float)0x1000000u;
}

}  // namespace daigame
