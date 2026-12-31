#include "bc7_ramp.hpp"
#include "bc7_tables.hpp"

#include <algorithm>
#include <cmath>

namespace gputex {

namespace {

enum { R, G, B, RR, GG, BB, RG, RB, GB, MOMENTS };

struct Masks {
    PixelMask of[2][BC7_PARTITIONS];                    /* half, partition */
    int second[BLOCK_PIXELS][BC7_PARTITIONS];           /* the same, turned over */
    float count[BC7_PARTITIONS];                        /* pixels of the second half */
};

const Masks &masks() {
    static const Masks made = [] {
        Masks m = {};
        for (int k = 0; k < BC7_PARTITIONS; ++k)
            for (int i = 0; i < BLOCK_PIXELS; ++i) {
                const int in = BC7_HALVES[k] >> i & 1;
                m.of[1][k].in[i] = m.second[i][k] = -in;
                m.of[0][k].in[i] = in - 1;
                m.count[k] += (float)in;
            }
        return m;
    }();
    return made;
}

/* What the pixels of every partition's half are, summed: MOMENTS lists of 64. */
struct Halves {
    float m[MOMENTS][BC7_PARTITIONS];
    float count[BC7_PARTITIONS];
};

/* How far the pixels of each half are off a straight ramp, added to `off`. No
 * branches in here: it runs for eight partitions at once. */
void add_off_axis(const Halves &h, float *off) {
    for (int k = 0; k < BC7_PARTITIONS; ++k) {
        const float r = h.m[R][k] / h.count[k], g = h.m[G][k] / h.count[k], b = h.m[B][k] / h.count[k];
        const float xx = h.m[RR][k] - h.m[R][k] * r, yy = h.m[GG][k] - h.m[G][k] * g, zz = h.m[BB][k] - h.m[B][k] * b;
        const float xy = h.m[RG][k] - h.m[R][k] * g, xz = h.m[RB][k] - h.m[R][k] * b, yz = h.m[GB][k] - h.m[G][k] * b;
        /* two steps of the power iteration, from the sum of the rows with their signs lined up */
        const float sy = xy < 0 ? -1.0f : 1.0f, sz = xz < 0 ? -1.0f : 1.0f;
        float x = xx + sy * xy + sz * xz, y = xy + sy * yy + sz * yz, z = xz + sy * yz + sz * zz;
        for (int step = 0; step < 2; ++step) {
            const float nx = xx * x + xy * y + xz * z, ny = xy * x + yy * y + yz * z, nz = xz * x + yz * y + zz * z;
            const float size = 1.0f / (std::fabs(nx) + std::fabs(ny) + std::fabs(nz) + 1e-6f);
            x = nx * size; y = ny * size; z = nz * size;
        }
        const float along = xx * x * x + yy * y * y + zz * z * z + 2 * (xy * x * y + xz * x * z + yz * y * z);
        off[k] += xx + yy + zz - along / (x * x + y * y + z * z + 1e-12f);
    }
}

} // namespace

const PixelMask &half_mask(int partition, int half) { return masks().of[half][partition]; }

int best_partition(const BlockPixels &px) {
    const Masks &m = masks();
    int value[MOMENTS][BLOCK_PIXELS];
    for (int i = 0; i < BLOCK_PIXELS; ++i) {
        const int r = px.v[0][i], g = px.v[1][i], b = px.v[2][i];
        value[R][i] = r; value[G][i] = g; value[B][i] = b;
        value[RR][i] = r * r; value[GG][i] = g * g; value[BB][i] = b * b;
        value[RG][i] = r * g; value[RB][i] = r * b; value[GB][i] = g * b;
    }
    Halves first, second;
    for (int n = 0; n < MOMENTS; ++n) {
        int all = 0, in[BC7_PARTITIONS] = {};
        for (int i = 0; i < BLOCK_PIXELS; ++i) all += value[n][i];
        for (int i = 0; i < BLOCK_PIXELS; ++i)
            for (int k = 0; k < BC7_PARTITIONS; ++k) in[k] += value[n][i] & m.second[i][k];
        for (int k = 0; k < BC7_PARTITIONS; ++k) { second.m[n][k] = (float)in[k]; first.m[n][k] = (float)(all - in[k]); }
    }
    for (int k = 0; k < BC7_PARTITIONS; ++k) { second.count[k] = m.count[k]; first.count[k] = BLOCK_PIXELS - m.count[k]; }
    float off[BC7_PARTITIONS] = {};
    add_off_axis(first, off);
    add_off_axis(second, off);
    return (int)(std::min_element(off, off + BC7_PARTITIONS) - off);
}

} // namespace gputex
