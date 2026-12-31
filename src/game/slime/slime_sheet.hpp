// A skin of points in rows, and the odd shapes slime is put together from.
#ifndef DAI_GAME_SLIME_SHEET_HPP
#define DAI_GAME_SLIME_SHEET_HPP

#include "../shapes/mesh_data.hpp"
#include "particles/lattice_noise.hpp"

#include <functional>
#include <vector>

namespace daigame {

// `closed`: each row is a ring. Seen from outside the rows follow each other upwards when
// the points of a row run from the right to the left.
struct Sheet {
    int across, rows;
    bool closed;
    std::vector<dai_vec3> points;

    Sheet(int across_, int rows_, bool closed_)
        : across(across_), rows(rows_), closed(closed_), points((size_t)across_ * rows_) {}
    dai_vec3 &at(int i, int row) { return points[(size_t)row * across + i]; }
    const dai_vec3 &at(int i, int row) const { return points[(size_t)row * across + i]; }
};

// Smooth all over. `carried`: how far up the mass has moved; its fine relief moves along.
void add_sheet(const Sheet &sheet, float carried, MeshData *out);

// Along `path` 0..1, `radius` thick there.
void add_thread(const std::function<dai_vec3(float)> &path, const std::function<float(float)> &radius, float carried,
                MeshData *out);
void add_ball(dai_vec3 middle, dai_vec3 radii, float carried, MeshData *out);

// 0..1, another one for every `which` and `seed`; and noise of -1..1.
float slime_random(uint32_t seed, int which, int use);
float slime_noise(float x, float y, float z, uint32_t seed);

// slime_noise() of one place on the ground after the other upwards.
class SlimeNoiseUp {
public:
    SlimeNoiseUp(float x, float z, uint32_t seed);
    float at(float y) { return 2 * noise_.at(y + higher_) - 1; }

private:
    float higher_;
    daiparticles::NoiseUp noise_;
};

float between(float from, float to, float x);       // smoothstep

}  // namespace daigame

#endif
