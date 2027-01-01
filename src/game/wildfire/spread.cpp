#include "spread.hpp"

#include <algorithm>
#include <cmath>

namespace daifire {
namespace {

const float WIND_PUSH = 0.35f;     // share of the spread speed one m/s of wind adds or takes
const float LEAST_PUSH = 0.15f;    // fire still creeps against a strong wind
const float RAGGED = 0.6f;         // how much the cells differ, so that the front is no circle

float roll(uint32_t seed, uint32_t n) {
    uint32_t h = (n + 1) * 2654435761u ^ seed * 2246822519u;
    h ^= h >> 15;
    h *= 2246822519u;
    h ^= h >> 13;
    return (h & 0xffff) / 65535.0f;
}

}  // namespace

void Grid::make(int cells_x, int cells_z, float cell, const Rules &rules) {
    width_ = cells_x;
    depth_ = cells_z;
    cell_ = cell;
    rules_ = rules;
    const size_t n = (size_t)width_ * depth_;
    state_.assign(n, Cell::fresh);
    heat_.assign(n, 0);
    left_.assign(n, 0);
    needs_.resize(n);
    for (size_t i = 0; i < n; ++i) needs_[i] = 1 + RAGGED * (roll(rules.seed, (uint32_t)i) - 0.5f) * 2;
    burning_ = burnt_ = 0;
}

bool Grid::ignite(int x, int z) {
    if (x < 0 || z < 0 || x >= width_ || z >= depth_ || at(x, z) != Cell::fresh) return false;
    state_[index(x, z)] = Cell::burning;
    left_[index(x, z)] = rules_.burns;
    ++burning_;
    return true;
}

// Heat of 1 is what a cell needs on average; a neighbour at `speed` gives it in cell / speed.
void Grid::heat_neighbours(int x, int z, float seconds) {
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = x + dx, nz = z + dz;
            if ((!dx && !dz) || nx < 0 || nz < 0 || nx >= width_ || nz >= depth_) continue;
            if (at(nx, nz) != Cell::fresh) continue;
            const float distance = std::sqrt((float)(dx * dx + dz * dz));
            const float along = (dx * rules_.wind_x + dz * rules_.wind_z) / distance;
            const float push = std::max(LEAST_PUSH, 1 + WIND_PUSH * along);
            heat_[index(nx, nz)] += seconds * rules_.speed * push / (cell_ * distance * distance);
        }
}

void Grid::step(float seconds) {
    std::vector<int> alight;
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            if (at(x, z) == Cell::burning) alight.push_back((int)index(x, z));
    for (int i : alight) {
        heat_neighbours(i % width_, i / width_, seconds);
        left_[i] -= seconds;
        if (left_[i] > 0) continue;
        state_[i] = Cell::burnt;
        --burning_;
        ++burnt_;
    }
    for (int z = 0; z < depth_; ++z)
        for (int x = 0; x < width_; ++x)
            if (heat_[index(x, z)] >= needs_[index(x, z)]) ignite(x, z);
}

}  // namespace daifire
