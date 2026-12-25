#include "scatter_rules.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dailand {
namespace {

const float SQUARE_METRES = 10000.0f;       // of a hectare
const float FULL_TURN = 6.2831853f;

// Repeatable numbers in 0..1 for one cell of the ground.
class Dice {
public:
    Dice(int32_t x, int32_t z, uint32_t seed)
        : state_((uint32_t)x * 0x9E3779B1u ^ (uint32_t)z * 0x85EBCA77u ^ seed * 0xC2B2AE3Du) {
        next();
    }
    float roll() { return (float)(next() >> 8) / 16777216.0f; }
    float between(float a, float b) { return a + (b - a) * roll(); }

private:
    uint32_t next() {
        state_ += 0x9E3779B9u;
        uint32_t h = state_;
        h = (h ^ (h >> 16)) * 0x85EBCA6Bu;
        h = (h ^ (h >> 13)) * 0xC2B2AE35u;
        return h ^ (h >> 16);
    }
    uint32_t state_;
};

float stray(Dice *dice, float tint) { return 1 + tint * dice->between(-1, 1); }

bool under_water(const dai_water_desc *water, const dai_vec3 &p) {
    return water && p.y < water->level && p.x >= water->min_x && p.x <= water->max_x && p.z >= water->min_z &&
           p.z <= water->max_z;
}

bool allowed(const ScatterRules &rules, const Ground &ground, dai_vec3 *p) {
    if (ground.map) {
        if (!ground.height_at(p->x, p->z, &p->y)) return false;
        if (ground.steepness_at(p->x, p->z) > rules.slope) return false;
    }
    if (rules.low != rules.high && (p->y < rules.low || p->y > rules.high)) return false;
    return !under_water(rules.water, *p);
}

}  // namespace

std::vector<dai_scatter_place> scatter_by_rule(const ScatterRules &rules, const Ground &ground, dai_vec3 middle,
                                               float *density) {
    std::vector<dai_scatter_place> out;
    const float area = rules.size_x * rules.size_z;
    if (!(rules.density > 0) || !(area > 0)) return out;
    *density = std::min(rules.density, (float)MAX_PLACES * SQUARE_METRES / area);
    // One copy somewhere in every cell: by chance, but without heaps and holes.
    const float cell = std::sqrt(SQUARE_METRES / *density);
    const float half_x = rules.size_x * 0.5f, half_z = rules.size_z * 0.5f;
    const int32_t last_x = (int32_t)std::floor(half_x / cell), last_z = (int32_t)std::floor(half_z / cell);
    for (int32_t z = -last_z - 1; z <= last_z; ++z)
        for (int32_t x = -last_x - 1; x <= last_x; ++x) {
            Dice dice(x, z, rules.seed);
            const float from_x = ((float)x + dice.roll()) * cell, from_z = ((float)z + dice.roll()) * cell;
            if (std::fabs(from_x) > half_x || std::fabs(from_z) > half_z) continue;
            dai_vec3 p{ middle.x + from_x, middle.y, middle.z + from_z };
            if (!allowed(rules, ground, &p)) continue;
            const float yaw = dice.between(0, FULL_TURN), scale = dice.between(rules.smallest, rules.largest);
            out.push_back({ p, yaw, scale, stray(&dice, rules.tint), 1, 0, 0 });
        }
    return out;
}

bool read_places(const char *text, size_t size, dai_vec3 node, float tint, std::vector<dai_scatter_place> *out,
                 std::string *error) {
    const std::string all(text, size);
    int line_number = 0;
    for (size_t at = 0; at < all.size();) {
        const size_t end = std::min(all.find('\n', at), all.size());
        std::string line = all.substr(at, end - at);
        line = line.substr(0, line.find('#'));
        at = end + 1;
        ++line_number;
        if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
        float x = 0, y = 0, z = 0, yaw = 0, scale = 1, width = 1, lean_x = 0, lean_z = 0;
        if (std::sscanf(line.c_str(), "%f %f %f %f %f %f %f %f", &x, &y, &z, &yaw, &scale, &width, &lean_x, &lean_z) < 3) {
            *error = "line " + std::to_string(line_number) + ": expected x y z yaw scale width lean_x lean_z";
            return false;
        }
        Dice dice(line_number, 0, 0);
        out->push_back({ { node.x + x, node.y + y, node.z + z }, yaw / 360.0f * FULL_TURN, scale, stray(&dice, tint),
                         width, lean_x / 360.0f * FULL_TURN, lean_z / 360.0f * FULL_TURN });
    }
    if (out->size() <= MAX_PLACES) return true;
    *error = std::to_string(out->size()) + " places, " + std::to_string(MAX_PLACES) + " at most";
    return false;
}

}  // namespace dailand
