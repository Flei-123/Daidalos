// A convex piece of collision geometry and the columns of a grid it fills.
#pragma once

#include "daidalos.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace dainav {

struct Solid {
    std::vector<dai_vec3> triangles;    // three corners each
    dai_vec3 centre{};
};

// One Solid per convex part of the body's shape, at the given pose.
void append_solids(const dai_body_desc &body, const dai_compound_part *parts, uint32_t part_count,
                   dai_vec3 position, dai_quat rotation, std::vector<Solid> *out);

// The square cells the ground is divided into.
struct Frame {
    float x0 = 0, z0 = 0, cell = 0.25f;
    int nx = 0, nz = 0;
    int column(int x, int z) const { return z * nx + x; }
    bool inside(int x, int z) const { return x >= 0 && z >= 0 && x < nx && z < nz; }
    int cell_x(float x) const;
    int cell_z(float z) const;
};

// Calls `emit` once per column the solid reaches into: its lowest and highest
// point there and how level the highest surface is (normal y, 0 = a wall).
void rasterize(const Solid &solid, const Frame &frame,
               const std::function<void(int column, float low, float high, float level)> &emit);

}  // namespace dainav
