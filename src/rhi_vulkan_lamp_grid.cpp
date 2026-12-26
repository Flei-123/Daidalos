#include "rhi_vulkan_lamp_grid.hpp"

#include <algorithm>
#include <cmath>

namespace {

const float AROUND = 0.05f;     // metres a lamp is taken to reach farther than it does, against rounding

struct Span { float from, to; };

Span reach_of(const GpuLight *lamps, uint32_t count, int axis) {
    Span all{ INFINITY, -INFINITY };
    for (uint32_t i = 0; i < count; ++i) {
        const float reach = lamps[i].range + AROUND;
        all.from = std::min(all.from, lamps[i].position[axis] - reach);
        all.to = std::max(all.to, lamps[i].position[axis] + reach);
    }
    return all;
}

int cell_at(const LampGrid &g, int axis, float metres) {
    const float cell = (metres - g.corner[axis]) * g.per_metre[axis];
    return (int)std::clamp(cell, 0.0f, (float)(LampGrid::SIDE - 1));
}

// Metres from `at` to the nearer edge of a cell, 0 within it.
float beside(const LampGrid &g, int axis, int cell, float at) {
    const float from = g.corner[axis] + (float)cell / g.per_metre[axis], to = from + 1.0f / g.per_metre[axis];
    return std::max({ from - at, at - to, 0.0f });
}

void enter(const GpuLight &lamp, uint32_t number, LampGrid *g) {
    const float x = lamp.position[0], z = lamp.position[2], reach = lamp.range + AROUND;
    for (int row = cell_at(*g, 1, z - reach); row <= cell_at(*g, 1, z + reach); ++row)
        for (int column = cell_at(*g, 0, x - reach); column <= cell_at(*g, 0, x + reach); ++column) {
            const float dx = beside(*g, 0, column, x), dz = beside(*g, 1, row, z);
            if (dx * dx + dz * dz > reach * reach) continue;
            g->reached_by[row * LampGrid::SIDE + column][number / 32] |= 1u << (number % 32);
        }
}

} // namespace

void vk_lamp_grid_fill(const GpuLight *lamps, uint32_t count, LampGrid *out) {
    *out = LampGrid{};
    if (!count) return;
    for (int side = 0; side < 2; ++side) {
        const Span all = reach_of(lamps, count, side * 2);
        out->corner[side] = all.from;
        out->per_metre[side] = (float)LampGrid::SIDE / (all.to - all.from);
    }
    for (uint32_t i = 0; i < count; ++i) enter(lamps[i], i, out);
}
