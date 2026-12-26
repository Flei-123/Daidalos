// The grid that tells a surface which lamps may reach it: it never leaves out one that
// does, and it leaves out most of those that do not.

#include "rhi_vulkan_lamp_grid.hpp"

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

GpuLight lamp(float x, float y, float z, float range) {
    GpuLight l{};
    l.position[0] = x; l.position[1] = y; l.position[2] = z;
    l.range = range;
    return l;
}

// As lamp_cell() and next_lamp() in shaders/include/lamps.glsl.
bool listed(const LampGrid &g, float x, float z, uint32_t number) {
    const float column = std::floor((x - g.corner[0]) * g.per_metre[0]), row = std::floor((z - g.corner[1]) * g.per_metre[1]);
    if (column < 0 || row < 0 || column >= LampGrid::SIDE || row >= LampGrid::SIDE) return false;
    return g.reached_by[(uint32_t)row * LampGrid::SIDE + (uint32_t)column][number / 32] >> (number % 32) & 1;
}

bool reaches(const GpuLight &l, float x, float z) {
    const float dx = l.position[0] - x, dz = l.position[2] - z;
    return dx * dx + dz * dz < l.range * l.range;
}

void test_a_street_of_lamps() {
    std::mt19937 dice(7);
    std::uniform_real_distribution<float> place(-60, 60), range(2, 12);
    std::vector<GpuLight> lamps;
    for (uint32_t i = 0; i < DAI_MAX_LIGHTS; ++i) lamps.push_back(lamp(place(dice), 3, place(dice), range(dice)));
    static LampGrid grid;
    vk_lamp_grid_fill(lamps.data(), (uint32_t)lamps.size(), &grid);
    int missed = 0, needed = 0, offered = 0;
    for (int i = 0; i < 4000; ++i) {
        const float x = place(dice) * 1.3f, z = place(dice) * 1.3f;
        for (uint32_t n = 0; n < lamps.size(); ++n) {
            const bool there = listed(grid, x, z, n), wanted = reaches(lamps[n], x, z);
            missed += wanted && !there;
            needed += wanted;
            offered += there;
        }
    }
    std::printf("  %.1f of %u lamps reach a place, %.1f are looked at\n", needed / 4000.0, DAI_MAX_LIGHTS, offered / 4000.0);
    CHECK(missed == 0, "%d lamps left out where they shine", missed);
    CHECK(offered < needed * 2, "%d looked at for %d", offered, needed);
}

void test_one_lamp_and_none() {
    static LampGrid grid;
    const GpuLight one = lamp(1000, 5, -2000, 4);
    vk_lamp_grid_fill(&one, 1, &grid);
    CHECK(listed(grid, 1000, -2000, 0) && listed(grid, 1003.9f, -2000, 0) && listed(grid, 1000, -2003.9f, 0),
          "a lamp far from the origin misses its own surroundings");
    CHECK(!listed(grid, 1010, -2000, 0) && !listed(grid, 0, 0, 0), "a lamp is listed out of its reach");
    vk_lamp_grid_fill(nullptr, 0, &grid);
    CHECK(!listed(grid, 0, 0, 0), "no lamps, but one is listed");
}

}  // namespace

int main() {
    test_a_street_of_lamps();
    test_one_lamp_and_none();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
