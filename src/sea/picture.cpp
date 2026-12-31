#include "picture.hpp"

#include <algorithm>
#include <cmath>

namespace daisea {
namespace {

const double STEP = 0.25;               // seconds between two moments foam is remembered from
const float FOAM_LASTS = 1.3f;          // seconds until a third of it is left
const float LEAST_FOAM = 1e9f;          // none remembered: what is squeezed now decides
const float STEEPEST = 0.35f;           // share of its width a squeezed slope keeps at least

// Differences between neighbours, along the world's axes.
struct Compass {
    float c, s, per_metre;
    explicit Compass(const Tile &tile)
        : c(std::cos(tile.turn)), s(std::sin(tile.turn)), per_metre((float)SIDE / tile.metres * 0.5f) {}
};

// Climbs of `v` along the world's axes for the points of row `j`; the tile repeats. The two
// ends of a row are apart, so what lies between them is one plain loop.
struct Climb {
    float along_x[SIDE], along_z[SIDE];
    Climb(const float *v, int j, const Compass &k) {
        const float *row = v + j * SIDE;
        const float *front = v + ((j + SIDE - 1) % SIDE) * SIDE, *back = v + ((j + 1) % SIDE) * SIDE;
        float across[SIDE];
        across[0] = row[1] - row[SIDE - 1];
        for (int i = 1; i < SIDE - 1; ++i) across[i] = row[i + 1] - row[i - 1];
        across[SIDE - 1] = row[0] - row[SIDE - 2];
        for (int i = 0; i < SIDE; ++i) {
            const float along = back[i] - front[i];
            along_x[i] = (k.c * across[i] - k.s * along) * k.per_metre;
            along_z[i] = (k.s * across[i] + k.c * along) * k.per_metre;
        }
    }
};

struct Fields { alignas(32) float x[CELLS], y[CELLS], z[CELLS], foam[CELLS]; };

void between(const Moved &a, const Moved &b, float share, Fields *out) {
    for (int i = 0; i < CELLS; ++i) {
        out->x[i] = a.x[i] + (b.x[i] - a.x[i]) * share;
        out->y[i] = a.y[i] + (b.y[i] - a.y[i]) * share;
        out->z[i] = a.z[i] + (b.z[i] - a.z[i]) * share;
    }
}

// Four numbers per point, as the renderer takes them.
void interleave(const float *a, const float *b, const float *c, const float *d, int count, float *out) {
    for (int i = 0; i < count; ++i) {
        out[i * 4] = a[i]; out[i * 4 + 1] = b[i]; out[i * 4 + 2] = c[i]; out[i * 4 + 3] = d[i];
    }
}

// Squeezed water is steeper than the slope between points at rest says.
void slopes_of(const Tile &tile, const Fields &f, const float *foam, float *slopes) {
    const Compass k(tile);
    for (int j = 0; j < SIDE; ++j) {
        const Climb x(f.x, j, k), y(f.y, j, k), z(f.z, j, k);
        float sx[SIDE], sz[SIDE], squares[SIDE], squeezed[SIDE];
        for (int i = 0; i < SIDE; ++i) {
            sx[i] = y.along_x[i] / std::max(1 + x.along_x[i], STEEPEST);
            sz[i] = y.along_z[i] / std::max(1 + z.along_z[i], STEEPEST);
            squares[i] = sx[i] * sx[i] + sz[i] * sz[i];
            squeezed[i] = std::max(-(x.along_x[i] + z.along_z[i]), foam[j * SIDE + i]);
        }
        interleave(sx, sz, squares, squeezed, SIDE, slopes + j * SIDE * 4);
    }
}

void squeeze_of(const Tile &tile, const Moved &m, float *squeeze) {
    const Compass k(tile);
    for (int j = 0; j < SIDE; ++j) {
        const Climb x(m.x, j, k), z(m.z, j, k);
        for (int i = 0; i < SIDE; ++i) squeeze[j * SIDE + i] = -(x.along_x[i] + z.along_z[i]);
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

void Picture::weigh_foam(double seconds, float weight[REMEMBERED]) const {
    for (int i = 0; i < REMEMBERED; ++i) {
        const float age = (float)(seconds - (double)(step_ - i) * STEP), longest = (float)(STEP * (REMEMBERED - 1));
        // comes and goes softly: a step that joins or leaves must not show
        weight[i] = std::min(1.0f, age / (float)STEP) * std::exp(-age / FOAM_LASTS) *
                    std::min(1.0f, std::max(0.0f, (longest - age) / (float)STEP));
    }
}

void Picture::foam_of(int tile, const float weight[REMEMBERED], float *foam) const {
    std::fill(foam, foam + CELLS, -LEAST_FOAM);
    for (int i = 0; i < REMEMBERED; ++i) {
        const float *squeeze = past_[((step_ - i) % REMEMBERED + REMEMBERED) % REMEMBERED].of[tile];
        for (int at = 0; at < CELLS; ++at) foam[at] = std::max(foam[at], squeeze[at] * weight[i]);
    }
}

void Picture::draw(Field *field, double from, double to, float share) {
    moved_.resize((size_t)TILES * CELLS * 4);
    slopes_.resize((size_t)TILES * CELLS * 4);
    static thread_local Fields now;
    static const float UNUSED[CELLS] = {};
    const double seconds = from + (to - from) * share;
    remember(field, seconds);
    float weight[REMEMBERED];
    weigh_foam(seconds, weight);
    const Moment &a = field->at(from), &b = field->at(to);
    for (int t = 0; t < TILES; ++t) {
        between(a.tile[t], b.tile[t], share, &now);
        foam_of(t, weight, now.foam);
        slopes_of(TILE[t], now, now.foam, &slopes_[(size_t)t * CELLS * 4]);
        interleave(now.x, now.y, now.z, UNUSED, CELLS, &moved_[(size_t)t * CELLS * 4]);
    }
}

}  // namespace daisea
