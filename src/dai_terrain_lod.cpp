#include "dai_terrain_lod.hpp"

#include "dai_parallel.hpp"

#include <cmath>

namespace daiterrain {
namespace {

float at(const Grid &g, int x, int z) {
    int last = (int)g.samples - 1;
    x = x < 0 ? 0 : (x > last ? last : x);
    z = z < 0 ? 0 : (z > last ? last : z);
    return g.heights[(size_t)z * g.samples + x];
}

void leaf_extents(const Grid &g, Tree *t) {
    uint32_t side = t->side[0];
    for (uint32_t nz = 0; nz < side; ++nz)
        for (uint32_t nx = 0; nx < side; ++nx) {
            float lo = 1e30f, hi = -1e30f;
            for (uint32_t z = 0; z <= kNodeQuads; ++z)
                for (uint32_t x = 0; x <= kNodeQuads; ++x) {
                    float h = at(g, (int)(nx * kNodeQuads + x), (int)(nz * kNodeQuads + z));
                    lo = std::fmin(lo, h); hi = std::fmax(hi, h);
                }
            t->min_y[0][nz * side + nx] = lo;
            t->max_y[0][nz * side + nx] = hi;
        }
}

void merge_extents(Tree *t, uint32_t l) {
    uint32_t side = t->side[l], below = t->side[l - 1];
    for (uint32_t nz = 0; nz < side; ++nz)
        for (uint32_t nx = 0; nx < side; ++nx) {
            float lo = 1e30f, hi = -1e30f;
            for (uint32_t k = 0; k < 4; ++k) {
                uint32_t cx = nx * 2 + (k & 1), cz = nz * 2 + (k >> 1);
                if (cx >= below || cz >= below) continue;
                lo = std::fmin(lo, t->min_y[l - 1][cz * below + cx]);
                hi = std::fmax(hi, t->max_y[l - 1][cz * below + cx]);
            }
            t->min_y[l][nz * side + nx] = lo;
            t->max_y[l][nz * side + nx] = hi;
        }
}

struct Box { float lo[3], hi[3]; };

Box node_box(const Grid &g, const Tree &t, uint32_t level, uint32_t nx, uint32_t nz) {
    uint32_t quads = kNodeQuads << level;
    float last = (float)(g.samples - 1);
    Box b;
    b.lo[0] = g.origin[0] + std::fmin((float)(nx * quads), last) * g.spacing;
    b.lo[2] = g.origin[2] + std::fmin((float)(nz * quads), last) * g.spacing;
    b.hi[0] = g.origin[0] + std::fmin((float)((nx + 1) * quads), last) * g.spacing;
    b.hi[2] = g.origin[2] + std::fmin((float)((nz + 1) * quads), last) * g.spacing;
    b.lo[1] = g.origin[1] + t.min_y[level][nz * t.side[level] + nx];
    b.hi[1] = g.origin[1] + t.max_y[level][nz * t.side[level] + nx];
    return b;
}

bool outside(const Box &b, const float (*planes)[4]) {
    for (int p = 0; p < 6; ++p) {
        float d = planes[p][3];
        for (int a = 0; a < 3; ++a) d += planes[p][a] * (planes[p][a] > 0 ? b.hi[a] : b.lo[a]);
        if (d < 0) return true;
    }
    return false;
}

float distance_to(const Box &b, const float *eye) {
    float sum = 0;
    for (int a = 0; a < 3; ++a) {
        float d = std::fmax(std::fmax(b.lo[a] - eye[a], eye[a] - b.hi[a]), 0.0f);
        sum += d * d;
    }
    return std::sqrt(sum);
}

void descend(const Grid &g, const Tree &t, const Selection &s, uint32_t level,
             uint32_t nx, uint32_t nz, std::vector<Node> *out) {
    if (nx >= t.side[level] || nz >= t.side[level]) return;
    Box b = node_box(g, t, level, nx, nz);
    if (s.planes && outside(b, s.planes)) return;
    if (level == 0 || distance_to(b, s.eye) > s.range0 * (float)(1u << (level - 1))) {
        float step = (float)(1u << level);
        out->push_back({ (float)nx * kNodeQuads * step, (float)nz * kNodeQuads * step, step, (float)level });
        return;
    }
    for (uint32_t k = 0; k < 4; ++k) descend(g, t, s, level - 1, nx * 2 + (k & 1), nz * 2 + (k >> 1), out);
}

float lattice(int x, int z, int period, int seed) {
    x %= period; z %= period;
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + (uint32_t)seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

// Value noise that wraps after `period` cells.
float tile_noise(float x, float z, int period, int seed) {
    int ix = (int)std::floor(x), iz = (int)std::floor(z);
    float fx = x - ix, fz = z - iz;
    float u = fx * fx * (3 - 2 * fx), v = fz * fz * (3 - 2 * fz);
    float a = lattice(ix, iz, period, seed), b = lattice(ix + 1, iz, period, seed);
    float c = lattice(ix, iz + 1, period, seed), d = lattice(ix + 1, iz + 1, period, seed);
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}

float ramp(float a, float b, float x) {
    float t = std::fmin(std::fmax((x - a) / (b - a), 0.0f), 1.0f);
    return t * t * (3 - 2 * t);
}

} // namespace

Tree build_tree(const Grid &g) {
    Tree t;
    uint32_t quads = g.samples - 1;
    while (t.levels < kMaxLevels && (kNodeQuads << (t.levels - 1)) < quads) ++t.levels;
    for (uint32_t l = 0; l < t.levels; ++l) {
        t.side[l] = (quads + (kNodeQuads << l) - 1) / (kNodeQuads << l);
        t.min_y[l].resize((size_t)t.side[l] * t.side[l]);
        t.max_y[l].resize((size_t)t.side[l] * t.side[l]);
        if (l == 0) leaf_extents(g, &t);
        else merge_extents(&t, l);
    }
    return t;
}

float min_range(float spacing) {
    float diagonal = 2.0f * kNodeQuads * spacing * 1.41421356f;   // a level 1 node
    return diagonal / kMorphStart * 1.2f;                         // 1.2: room for height
}

void select(const Grid &g, const Tree &t, const Selection &s, std::vector<Node> *out) {
    uint32_t top = t.levels - 1;
    for (uint32_t z = 0; z < t.side[top]; ++z)
        for (uint32_t x = 0; x < t.side[top]; ++x) descend(g, t, s, top, x, z, out);
}

std::vector<uint8_t> auto_weights(const Grid &g, const WeightRules &rules) {
    const bool usual = rules.rock_from == 0.0f && rules.rock_full == 0.0f;
    const auto climb = [](float degrees) { return std::tan(std::fmin(degrees, 89.0f) * 3.14159265f / 180.0f); };
    const float rock_from = climb(usual ? 35.0f : rules.rock_from), rock_full = climb(usual ? 51.0f : rules.rock_full);
    std::vector<uint8_t> out((size_t)g.samples * g.samples * 4);
    daipar::for_rows((int)g.samples, [&](int row) {
        const uint32_t z = (uint32_t)row;
        for (uint32_t x = 0; x < g.samples; ++x) {
            float dx = at(g, x + 1, z) - at(g, (int)x - 1, z), dz = at(g, x, z + 1) - at(g, x, (int)z - 1);
            float slope = std::sqrt(dx * dx + dz * dz) / (2.0f * g.spacing);
            float height = g.origin[1] + at(g, x, z);
            float rock = ramp(rock_from, std::fmax(rock_full, rock_from + 1e-3f), slope);
            float shore = (1.0f - rock) * (1.0f - ramp(0.4f, 1.8f, height - rules.shore_height));
            float patch = ramp(0.45f, 0.65f, tile_noise(x * g.spacing / 11.0f, z * g.spacing / 11.0f, 4096, 5));
            float other = (1.0f - rock - shore) * patch;
            const float w[4] = { 1.0f - rock - shore - other, rock, shore, other };
            uint8_t *p = &out[((size_t)z * g.samples + x) * 4];
            for (int c = 0; c < 4; ++c) p[c] = (uint8_t)std::lround(std::fmax(w[c], 0.0f) * 255.0f);
        }
    });
    return out;
}

std::vector<uint8_t> detail_noise(uint32_t size) {
    std::vector<uint8_t> out((size_t)size * size * 4);
    for (uint32_t z = 0; z < size; ++z)
        for (uint32_t x = 0; x < size; ++x)
            for (int c = 0; c < 4; ++c) {
                int period = 4 << c;
                float u = (float)x * period / size, v = (float)z * period / size;
                float n = 0.65f * tile_noise(u, v, period, c) + 0.35f * tile_noise(u * 4, v * 4, period * 4, c + 9);
                out[((size_t)z * size + x) * 4 + c] = (uint8_t)std::lround(n * 255.0f);
            }
    return out;
}

} // namespace daiterrain
