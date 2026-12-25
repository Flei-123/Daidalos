// Edge-lit glass: its emissive map and the lamps that carry its light (include/dai_glow.h).

#include "dai_glow.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

const float BODY = 0.62f, EDGE = 0.85f;     // brightness far from the outline, and what is added at it
const float EDGE_COLOR = 0.6f;              // how far the colour turns at the outline
const float SHEET_LEAST = 0.965f, SHEET_SPREAD = 0.07f;
const float PI = 3.14159265f;
const float LAMP_GAP = 0.5f;                // metres off the face, so the plate does not stand in its own light

float mixed(float a, float b, float t) { return a + (b - a) * t; }

float distance_to_line(dai_vec2 p, dai_vec2 a, dai_vec2 b) {
    const float x = b.x - a.x, y = b.y - a.y, length2 = x * x + y * y;
    const float t = length2 > 0 ? std::clamp(((p.x - a.x) * x + (p.y - a.y) * y) / length2, 0.0f, 1.0f) : 0.0f;
    return std::hypot(p.x - a.x - x * t, p.y - a.y - y * t);
}

float distance_to_outline(dai_vec2 p, const dai_vec2 *outline, uint32_t points) {
    float nearest = distance_to_line(p, outline[points - 1], outline[0]);
    for (uint32_t i = 0; i + 1 < points; ++i) nearest = std::min(nearest, distance_to_line(p, outline[i], outline[i + 1]));
    return nearest;
}

float sheet_brightness(float y, float sheet) {
    if (sheet <= 0) return 1;
    uint32_t h = (uint32_t)(int32_t)std::floor(y / sheet) * 2654435769u;
    h = (h ^ (h >> 15)) * 2246822519u;
    return SHEET_LEAST + SHEET_SPREAD * (float)((h ^ (h >> 13)) >> 8) / 16777215.0f;
}

uint8_t srgb(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    v = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
    return (uint8_t)std::lround(v * 255);
}

dai_light lamp(const dai_glow_plate &p, float side, float boost) {
    const float away = side * (p.depth / 2 + LAMP_GAP);
    const dai_vec3 at{ p.center.x + p.front.x * away, p.center.y + p.front.y * away, p.center.z + p.front.z * away };
    const dai_vec3 out{ p.front.x * side, p.front.y * side, p.front.z * side };
    // a surface of radiance L gives off L * area / pi per unit of colour, see docs/LIGHTING.md
    const float intensity = p.glow * (boost > 0 ? boost : 1) * p.size * p.size / PI;
    dai_light l = dai_light_area(at, out, p.right, p.size, p.size, p.color, intensity, p.range);
    l.unmirrored = 1;
    return l;
}

} // namespace

extern "C" float dai_glow_map(const dai_vec2 *outline, uint32_t points, float extent, const dai_glow_look *look,
                              uint32_t size, uint8_t *rgba) {
    if (!outline || points < 3 || extent <= 0 || !look || !size || !rgba) return 0;
    const float reach = look->reach > 0 ? look->reach : 0.03f * extent;
    const float body[3] = { look->body.x, look->body.y, look->body.z }, edge[3] = { look->edge.x, look->edge.y, look->edge.z };
    float brightest = 0;
    for (int c = 0; c < 3; ++c)
        brightest = std::max({ brightest, body[c], mixed(body[c], edge[c], EDGE_COLOR) });
    if (brightest <= 0) return 0;
    const float scale = brightest * (BODY + EDGE) * (SHEET_LEAST + SHEET_SPREAD);
    for (uint32_t row = 0; row < size; ++row)
        for (uint32_t col = 0; col < size; ++col) {
            const dai_vec2 p{ ((col + 0.5f) / size - 0.5f) * extent, ((row + 0.5f) / size - 0.5f) * extent };
            const float lit = std::exp(-distance_to_outline(p, outline, points) / reach);
            const float strength = (BODY + EDGE * lit) * sheet_brightness(p.y, look->sheet) / scale;
            uint8_t *out = rgba + ((size_t)row * size + col) * 4;
            for (int c = 0; c < 3; ++c) out[c] = srgb(mixed(body[c], edge[c], EDGE_COLOR * lit) * strength);
            out[3] = 255;
        }
    return scale;
}

extern "C" void dai_glow_lamps(const dai_glow_plate *plate, dai_light out[2]) {
    if (!plate || !out) return;
    out[0] = lamp(*plate, 1, plate->front_boost);
    out[1] = lamp(*plate, -1, plate->back_boost);
}
