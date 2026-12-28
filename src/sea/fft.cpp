#include "fft.hpp"

#include "sine.hpp"

#include <algorithm>
#include <utility>

namespace daisea {
namespace {

const int STAGES = 7;               // SIDE == 1 << STAGES
static_assert(SIDE == 1 << STAGES, "the transform halves SIDE down to 1");

struct Turns {
    float c[SIDE / 2], s[SIDE / 2];
    int partner[SIDE];              // the row whose number has the same bits backwards
    Turns() {
        for (int i = 0; i < SIDE / 2; ++i) sine_cosine((float)i / (float)SIDE, &s[i], &c[i]);
        for (int i = 0; i < SIDE; ++i) {
            partner[i] = 0;
            for (int bit = 0; bit < STAGES; ++bit) partner[i] |= ((i >> bit) & 1) << (STAGES - 1 - bit);
        }
    }
};

void swap_rows(Plane *p, int a, int b) {
    std::swap_ranges(p->re + a * SIDE, p->re + (a + 1) * SIDE, p->re + b * SIDE);
    std::swap_ranges(p->im + a * SIDE, p->im + (a + 1) * SIDE, p->im + b * SIDE);
}

void butterfly(float *__restrict ar, float *__restrict ai, float *__restrict br, float *__restrict bi,
               float c, float s) {
    for (int x = 0; x < SIDE; ++x) {
        const float tr = br[x] * c - bi[x] * s, ti = br[x] * s + bi[x] * c;
        br[x] = ar[x] - tr;
        bi[x] = ai[x] - ti;
        ar[x] += tr;
        ai[x] += ti;
    }
}

// All columns at once, each step on whole rows.
void transform_columns(Plane *p, const Turns &turns) {
    for (int i = 0; i < SIDE; ++i)
        if (i < turns.partner[i]) swap_rows(p, i, turns.partner[i]);
    for (int half = 1; half < SIDE; half *= 2)
        for (int first = 0; first < SIDE; first += 2 * half)
            for (int k = 0; k < half; ++k) {
                const int a = (first + k) * SIDE, b = a + half * SIDE, turn = k * (SIDE / 2 / half);
                butterfly(p->re + a, p->im + a, p->re + b, p->im + b, turns.c[turn], turns.s[turn]);
            }
}

// In blocks that fit the first level cache.
void transpose(float *v) {
    const int BLOCK = 16;
    for (int row = 0; row < SIDE; row += BLOCK)
        for (int column = row; column < SIDE; column += BLOCK)
            for (int i = row; i < row + BLOCK; ++i)
                for (int j = std::max(column, i + 1); j < column + BLOCK; ++j)
                    std::swap(v[i * SIDE + j], v[j * SIDE + i]);
}

}  // namespace

void to_places(Plane *plane) {
    static const Turns turns;
    transform_columns(plane, turns);
    transpose(plane->re);
    transpose(plane->im);
    transform_columns(plane, turns);
}

}  // namespace daisea
