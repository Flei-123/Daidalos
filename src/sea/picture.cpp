#include "picture.hpp"

#include <algorithm>
#include <cmath>

namespace daisea {
namespace {

const double STEP = 0.25;               // seconds between two moments foam is remembered from
const float FOAM_LASTS = 1.3f;          // seconds until a third of it is left
const float STEEPEST = 0.35f;           // share of its width a squeezed slope keeps at least

// Differences between neighbours, along the world's axes.
struct Compass {
    float c, s, per_metre;
    explicit Compass(const Tile &tile)
        : c(std::cos(tile.turn)), s(std::sin(tile.turn)), per_metre((float)SIDE / tile.metres * 0.5f) {}
};

struct Around { const float *here, *left, *right, *front, *back; };

// Rows of `v` next to row `j`; the tile repeats.
Around around(const float *v, int j) {
    const float *row = v + j * SIDE;
    return { row, row, row, v + ((j + SIDE - 1) % SIDE) * SIDE, v + ((j + 1) % SIDE) * SIDE };
}

float along_x(const Around &a, int i, const Compass &k) {
    const float du = a.right[(i + 1) & (SIDE - 1)] - a.left[(i + SIDE - 1) & (SIDE - 1)], dv = a.back[i] - a.front[i];
    return (k.c * du - k.s * dv) * k.per_metre;
}
float along_z(const Around &a, int i, const Compass &k) {
    const float du = a.right[(i + 1) & (SIDE - 1)] - a.left[(i + SIDE - 1) & (SIDE - 1)], dv = a.back[i] - a.front[i];
    return (k.s * du + k.c * dv) * k.per_metre;
}

struct Fields { alignas(32) float x[CELLS], y[CELLS], z[CELLS]; };

void between(const Moved &a, const Moved &b, float share, Fields *out) {
    for (int i = 0; i < CELLS; ++i) {
        out->x[i] = a.x[i] + (b.x[i] - a.x[i]) * share;
        out->y[i] = a.y[i] + (b.y[i] - a.y[i]) * share;
        out->z[i] = a.z[i] + (b.z[i] - a.z[i]) * share;
    }
}

// Squeezed water is steeper than the slope between points at rest says.
void slopes_of(const Tile &tile, const Fields &f, float *slopes) {
    const Compass k(tile);
    for (int j = 0; j < SIDE; ++j) {
        const Around x = around(f.x, j), y = around(f.y, j), z = around(f.z, j);
        for (int i = 0; i < SIDE; ++i) {
            const float wide_x = along_x(x, i, k), wide_z = along_z(z, i, k);
            const float sx = along_x(y, i, k) / std::max(1 + wide_x, STEEPEST);
            const float sz = along_z(y, i, k) / std::max(1 + wide_z, STEEPEST);
            float *out = slopes + (j * SIDE + i) * 4;
            out[0] = sx; out[1] = sz; out[2] = sx * sx + sz * sz; out[3] = -(wide_x + wide_z);
        }
    }
}

void squeeze_of(const Tile &tile, const Moved &m, float *squeeze) {
    const Compass k(tile);
    for (int j = 0; j < SIDE; ++j) {
        const Around x = around(m.x, j), z = around(m.z, j);
        for (int i = 0; i < SIDE; ++i) squeeze[j * SIDE + i] = -(along_x(x, i, k) + along_z(z, i, k));
    }
}

}  // namespace

void Picture::remember(Field *field, double seconds) {
    if (!past_) past_.reset(new Squeeze[REMEMBERED]);
    const long now = (long)std::floor(seconds / STEP);
    // a storm that grows changes the waves every tick; what foamed before stays foam
    const bool follows = step_ >= 0 && now >= step_ && now - step_ < REMEMBERED &&
                         (field->revision() == revision_ || now - step_ <= 1);
    for (long step = follows ? step_ + 1 : now - REMEMBERED + 1; step <= now; ++step) {
        Squeeze &s = past_[(step % REMEMBERED + REMEMBERED) % REMEMBERED];
        const Moment &m = field->at(std::max(0.0, (double)step * STEP));
        for (int t = 0; t < TILES; ++t) squeeze_of(TILE[t], m.tile[t], s.of[t]);
    }
    step_ = now;
    revision_ = field->revision();
}

void Picture::lay_foam(double seconds) {
    for (long step = step_ - REMEMBERED + 1; step <= step_; ++step) {
        const float age = (float)(seconds - (double)step * STEP), longest = (float)(STEP * (REMEMBERED - 1));
        // comes and goes softly: a step that joins or leaves must not show
        const float weight = std::min(1.0f, age / (float)STEP) * std::exp(-age / FOAM_LASTS) *
                             std::min(1.0f, std::max(0.0f, (longest - age) / (float)STEP));
        const Squeeze &s = past_[(step % REMEMBERED + REMEMBERED) % REMEMBERED];
        for (int t = 0; t < TILES; ++t) {
            float *out = &slopes_[(size_t)t * CELLS * 4];
            for (int i = 0; i < CELLS; ++i) out[i * 4 + 3] = std::max(out[i * 4 + 3], s.of[t][i] * weight);
        }
    }
}

void Picture::draw(Field *field, double from, double to, float share) {
    moved_.resize((size_t)TILES * CELLS * 4);
    slopes_.resize((size_t)TILES * CELLS * 4);
    static thread_local Fields now;
    const double seconds = from + (to - from) * share;
    remember(field, seconds);
    const Moment &a = field->at(from), &b = field->at(to);
    for (int t = 0; t < TILES; ++t) {
        between(a.tile[t], b.tile[t], share, &now);
        slopes_of(TILE[t], now, &slopes_[(size_t)t * CELLS * 4]);
        float *out = &moved_[(size_t)t * CELLS * 4];
        for (int i = 0; i < CELLS; ++i) {
            out[i * 4] = now.x[i]; out[i * 4 + 1] = now.y[i]; out[i * 4 + 2] = now.z[i];
        }
    }
    lay_foam(seconds);
}

}  // namespace daisea
