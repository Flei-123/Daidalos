#include "dirt_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

namespace daigame {
namespace {

const float TAU = 6.2831853f;
const int BLOT_CORNERS = 11;
const size_t MOST_LITTER = 1600;        // pieces of one node
const float TRACK_GAUGE = 0.75f;        // metres from the middle to a wheel rut
// Above the ground, one layer over the other, or they fight for the same pixel.
const float MUD_UP = 0.012f, TRACK_UP = 0.018f, PUDDLE_UP = 0.022f;

struct Dice {
    uint32_t state;
    float next() {                      // 0..1
        state = state * 1664525u + 1013904223u;
        return (float)(state >> 8) / (float)0x1000000u;
    }
    float between(float a, float b) { return a + (b - a) * next(); }
};

struct Spot {
    float x, z, along_x, along_z;       // a place and the way's direction there
};

// The way or the area as something to pick places from.
struct Field {
    std::vector<Spot> ends;             // the way's corners; empty = area
    std::vector<float> reach;           // metres along the way at each corner
    float area_x, area_z, width;

    float length() const { return reach.empty() ? 0 : reach.back(); }
    float square() const { return ends.empty() ? area_x * area_z : length() * width; }

    // `across`: -0.5 .. 0.5 of the width.
    Spot at(float metres, float across) const {
        size_t i = 1;
        while (i + 1 < reach.size() && reach[i] < metres) ++i;
        const Spot &a = ends[i - 1], &b = ends[i];
        const float part = std::max(1e-4f, reach[i] - reach[i - 1]), t = (metres - reach[i - 1]) / part;
        const float dx = (b.x - a.x) / part, dz = (b.z - a.z) / part, side = across * width;
        return { a.x + (b.x - a.x) * t - dz * side, a.z + (b.z - a.z) * t + dx * side, dx, dz };
    }

    Spot any(Dice &dice, float across) const {
        if (!ends.empty()) return at(dice.between(0, length()), across);
        const float way = dice.between(0, TAU);
        return { dice.between(-0.5f, 0.5f) * area_x, across * area_z, std::cos(way), std::sin(way) };
    }
};

Field field_of(const DirtSpec &spec) {
    Field f{ {}, {}, spec.area_x, spec.area_z, spec.width };
    for (const char *at = spec.points; *at;) {
        char *end = nullptr;
        const float x = std::strtof(at, &end);
        if (end == at) break;
        at = *end == ',' ? end + 1 : end;
        const float z = std::strtof(at, &end);
        if (end == at) break;
        at = end;
        const float before = f.ends.empty() ? 0 : f.reach.back() + std::hypot(x - f.ends.back().x, z - f.ends.back().z);
        f.ends.push_back({ x, z, 0, 0 });
        f.reach.push_back(before);
        while (*at == ' ') ++at;
    }
    if (f.ends.size() < 2) { f.ends.clear(); f.reach.clear(); }
    return f;
}

struct Layer {
    MeshData &mesh;
    const GroundHeight &ground;

    dai_vec3 on(float x, float z, float up) const { return { x, ground(x, z) + up, z }; }

    // An uneven flat patch, `long_side` along the given direction.
    void blot(const Spot &s, float long_side, float short_side, float up, Dice &dice) const {
        dai_vec3 rim[BLOT_CORNERS];
        for (int i = 0; i < BLOT_CORNERS; ++i) {
            const float a = TAU * i / BLOT_CORNERS, r = dice.between(0.55f, 1.0f);
            const float u = std::cos(a) * long_side * r, v = std::sin(a) * short_side * r;
            rim[i] = on(s.x + s.along_x * u - s.along_z * v, s.z + s.along_z * u + s.along_x * v, up);
        }
        const dai_vec3 middle = on(s.x, s.z, up);
        for (int i = 0; i < BLOT_CORNERS; ++i) mesh.flat(middle, rim[(i + 1) % BLOT_CORNERS], rim[i]);
    }

    // A small lying wedge: scraps, twigs and clods differ only in their sides.
    void chip(const Spot &s, float length, float wide, float tall, float lift) const {
        const float x = s.along_x * length * 0.5f, z = s.along_z * length * 0.5f;
        const float wx = -s.along_z * wide * 0.5f, wz = s.along_x * wide * 0.5f;
        const dai_vec3 a = on(s.x - x - wx, s.z - z - wz, lift), b = on(s.x + x - wx, s.z + z - wz, lift + tall * 0.5f);
        const dai_vec3 c = on(s.x + x + wx, s.z + z + wz, lift), d = on(s.x - x + wx, s.z - z + wz, lift + tall);
        mesh.flat(a, d, c);
        mesh.flat(a, c, b);
        const dai_vec3 foot = on(s.x, s.z, -0.005f);
        mesh.flat(a, b, foot);
        mesh.flat(b, c, foot);
        mesh.flat(c, d, foot);
        mesh.flat(d, a, foot);
    }
};

Spot turned(Spot s, float angle) {
    const float c = std::cos(angle), n = std::sin(angle), x = s.along_x;
    s.along_x = x * c - s.along_z * n;
    s.along_z = x * n + s.along_z * c;
    return s;
}

void patches(const Field &f, const DirtSpec &spec, const GroundHeight &ground, DirtMeshes *out, Dice &dice) {
    const Layer mud{ out->layers[DIRT_MUD], ground }, puddle{ out->layers[DIRT_PUDDLE], ground };
    for (int i = (int)(f.square() * 0.35f * spec.mud); i > 0; --i)
        mud.blot(f.any(dice, dice.between(-0.42f, 0.42f)), dice.between(0.3f, 1.1f), dice.between(0.2f, 0.6f),
                 MUD_UP + dice.between(0, 0.003f), dice);
    for (int i = (int)(f.square() * 0.08f * spec.puddles); i > 0; --i)
        puddle.blot(f.any(dice, dice.between(-0.38f, 0.38f)), dice.between(0.4f, 1.3f), dice.between(0.2f, 0.7f),
                    PUDDLE_UP + dice.between(0, 0.002f), dice);
}

// Wheel ruts in two broken lines, footprints between and beside them.
void tracks(const Field &f, const DirtSpec &spec, const GroundHeight &ground, DirtMeshes *out, Dice &dice) {
    if (spec.ruts <= 0) return;
    const Layer layer{ out->layers[DIRT_TRACK], ground };
    for (float m = 0; m < f.length(); m += 0.45f)
        for (float side : { -TRACK_GAUGE, TRACK_GAUGE })
            if (dice.next() < spec.ruts)
                layer.blot(f.at(m, side / f.width + dice.between(-0.02f, 0.02f)), 0.34f, 0.09f, TRACK_UP, dice);
    for (int i = (int)(f.square() * 0.7f * spec.ruts); i > 0; --i)
        layer.blot(f.any(dice, dice.between(-0.45f, 0.45f)), 0.15f, 0.07f, TRACK_UP + 0.001f, dice);
}

void litter(const Field &f, const DirtSpec &spec, const GroundHeight &ground, DirtMeshes *out, Dice &dice) {
    const Layer paper{ out->layers[DIRT_PAPER], ground }, debris{ out->layers[DIRT_DEBRIS], ground };
    const size_t count = std::min(MOST_LITTER, (size_t)std::max(0.0f, f.square() * spec.litter));
    for (size_t i = 0; i < count; ++i) {
        // more of it near the sides, where feet and wind leave it
        const float side = dice.between(-0.5f, 0.5f), across = side * std::sqrt(std::fabs(side) * 2);
        const Spot s = turned(f.any(dice, across), dice.between(0, TAU));
        const float kind = dice.next();
        if (kind < 0.3f) paper.chip(s, dice.between(0.1f, 0.22f), 0.11f, dice.between(0.01f, 0.05f), 0.02f);
        else if (kind < 0.6f) debris.chip(s, dice.between(0.2f, 0.45f), 0.02f, 0.02f, 0.015f);        // a twig
        else debris.chip(s, dice.between(0.05f, 0.12f), dice.between(0.05f, 0.1f), 0.05f, 0.012f);    // a clod
    }
}

// Ploughed up banks along both sides.
void snow_edges(const Field &f, const DirtSpec &spec, const GroundHeight &ground, DirtMeshes *out, Dice &dice) {
    if (spec.snow <= 0) return;
    const Layer layer{ out->layers[DIRT_SNOW], ground };
    for (float side : { -0.5f, 0.5f })
        for (float m = 0; m < f.length(); m += 0.35f) {
            const Spot s = f.at(m, side + dice.between(-0.03f, 0.03f));
            layer.chip(turned(s, dice.between(-0.4f, 0.4f)), dice.between(0.4f, 0.7f), dice.between(0.3f, 0.6f),
                       dice.between(0.06f, 0.22f) * spec.snow, 0.02f);
        }
}

}  // namespace

DirtMeshes lay_dirt(const DirtSpec &spec, const GroundHeight &ground) {
    DirtMeshes out;
    const Field field = field_of(spec);
    Dice dice{ spec.seed * 2654435761u + 1 };
    patches(field, spec, ground, &out, dice);
    tracks(field, spec, ground, &out, dice);
    litter(field, spec, ground, &out, dice);
    snow_edges(field, spec, ground, &out, dice);
    return out;
}

}  // namespace daigame
