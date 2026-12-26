#include "pictures.hpp"

#include "dai_parallel.hpp"
#include "lattice_noise.hpp"

#include <algorithm>
#include <cmath>

namespace daiparticles {
namespace {

const int SIDE = (int)PUFF_SIZE, DEEP = 48;
const float THICKNESS = 9.0f;       // optical depth straight through the middle of a solid puff
const float SCATTERED = 0.35f;      // share of the light that reaches deep places on detours ...
const float DETOUR = 0.22f;         // ... which thin smoke stops as little as this

enum Direction { RIGHT, ABOVE, FROM_EYE, LEFT, BELOW, BEHIND, DIRECTIONS };

class Puff {
public:
    explicit Puff(int number) : density_((size_t)SIDE * SIDE * DEEP), light_(density_.size() * DIRECTIONS) {
        fill(number);
        // each way through the puff: first voxel, step and number of voxels of a row of them
        const int row = SIDE, layer = SIDE * SIDE;
        for (int z = 0; z < DEEP; ++z)
            for (int i = 0; i < SIDE; ++i) {
                const int line = z * layer + i * row, column = z * layer + i;
                walk(RIGHT, line + SIDE - 1, -1, SIDE, SIDE);
                walk(LEFT, line, 1, SIDE, SIDE);
                walk(ABOVE, column + (SIDE - 1) * row, -row, SIDE, SIDE);     // the last row is the top
                walk(BELOW, column, row, SIDE, SIDE);
            }
        for (int i = 0; i < layer; ++i) {
            walk(FROM_EYE, i, layer, DEEP, DEEP);
            walk(BEHIND, i + (DEEP - 1) * layer, -layer, DEEP, DEEP);
        }
    }

    // What the eye sees at a pixel: light per direction, and how solid the puff is.
    void look(int x, int y, float light[DIRECTIONS], float *solid) const {
        float clear = 1;
        std::fill_n(light, (int)DIRECTIONS, 0.0f);
        for (int z = 0; z < DEEP; ++z) {
            const size_t at = ((size_t)z * SIDE + y) * SIDE + x;
            const float stopped = clear * (1 - std::exp(-density_[at] * THICKNESS / DEEP));
            for (int d = 0; d < DIRECTIONS; ++d) light[d] += stopped * light_[at * DIRECTIONS + d];
            clear -= stopped;
        }
        *solid = 1 - clear;
        for (int d = 0; d < DIRECTIONS; ++d) light[d] /= std::max(*solid, 1e-4f);
    }

private:
    void fill(int number) {
        const float BUMPS = 2.6f, RAGGED = 1.5f;
        for (int z = 0; z < DEEP; ++z)
            for (int y = 0; y < SIDE; ++y)
                for (int x = 0; x < SIDE; ++x) {
                    const float px = (x + 0.5f) / SIDE * 2 - 1, py = (y + 0.5f) / SIDE * 2 - 1, pz = (z + 0.5f) / DEEP * 2 - 1;
                    const float away = std::sqrt(px * px + py * py + pz * pz);
                    if (away >= 1) continue;
                    // folded noise bulges like a cauliflower instead of waving like cloth
                    const float n = layered_noise(px * BUMPS + 31.0f * number, py * BUMPS, pz * BUMPS, 5);
                    const float bulge = 1 - std::fabs(2 * n - 1) * 1.6f;
                    const float lobe = layered_noise(px * 1.1f + 7.0f, py * 1.1f + 31.0f * number, pz * 1.1f, 2) - 0.5f;
                    const float d = (0.68f + lobe * 0.75f - away + (bulge - 0.62f) * 0.5f * RAGGED * (0.35f + away)) * 4.5f;
                    const float rim = std::min((1 - away) * 5, 1.0f);       // never cut off by the square
                    density_[((size_t)z * SIDE + y) * SIDE + x] = std::min(std::max(d, 0.0f), 1.0f) * rim;
                }
    }

    void walk(Direction d, int first, int step, int count, int across) {
        float depth = 0;
        for (int i = 0, at = first; i < count; ++i, at += step) {
            const float half = density_[at] * THICKNESS * 0.5f / across;
            depth += half;
            light_[(size_t)at * DIRECTIONS + d] = (1 - SCATTERED) * std::exp(-depth) + SCATTERED * std::exp(-DETOUR * depth);
            depth += half;
        }
    }

    std::vector<float> density_, light_;
};

uint8_t byte(float v) { return (uint8_t)(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f); }

void paint(uint32_t number, PuffPictures *out) {
    const Puff puff((int)number);
    const uint32_t left = number % PUFF_COLUMNS * PUFF_SIZE, top = number / PUFF_COLUMNS * PUFF_SIZE;
    for (int y = 0; y < SIDE; ++y)
        for (int x = 0; x < SIDE; ++x) {
            float light[DIRECTIONS], solid = 0;
            puff.look(x, y, light, &solid);
            const size_t at = ((size_t)(top + y) * out->near_sides.width + left + x) * 4;
            for (int c = 0; c < 3; ++c) {
                out->near_sides.rgba[at + c] = byte(light[RIGHT + c]);
                out->far_sides.rgba[at + c] = byte(light[LEFT + c]);
            }
            out->near_sides.rgba[at + 3] = byte(solid);
            out->far_sides.rgba[at + 3] = byte(layered_noise(x * 0.045f + 50.0f * number, y * 0.045f, 3.5f, 4));
        }
}

}  // namespace

PuffPictures puff_pictures() {
    PuffPictures out;
    for (Picture *p : { &out.near_sides, &out.far_sides }) {
        p->width = PUFF_COLUMNS * PUFF_SIZE;
        p->height = PUFF_ROWS * PUFF_SIZE;
        p->rgba.assign((size_t)p->width * p->height * 4, 0);
    }
    daipar::for_rows((int)(PUFF_COLUMNS * PUFF_ROWS), [&](int number) { paint((uint32_t)number, &out); }, 1);
    return out;
}

}  // namespace daiparticles
