// Patterns out of nothing: noise, cells and scales. All of them are periodic
// over the tile, so a surface has no seam.
//
// A row is worked in spans that stay inside one lattice cell: everything that
// depends on the cell (hashes, gradients, feature points) is looked up once per
// span, and the loop over its pixels is plain arithmetic.
#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

const int MAX_CELLS = 4096;
const uint32_t OCTAVE_SEED = 131u;

int cell_count(float v) { return std::max(1, std::min(MAX_CELLS, (int)(v + 0.5f))); }

/* "cells_y" 0 means square cells. */
void cell_counts(const Node &n, int *cx, int *cy) {
    *cx = cell_count(param_of(n, "cells"));
    const float y = param_of(n, "cells_y");
    *cy = y > 0.0f ? cell_count(y) : *cx;
}

/* Where the pixels of one row or column fall in a lattice of `cells`. */
struct Axis {
    std::vector<int>   cell;
    std::vector<float> at;      /* position in cells            */
    Axis(int size, int cells) : cell(size), at(size) {
        for (int i = 0; i < size; ++i) {
            at[i] = ((float)i + 0.5f) / (float)size * (float)cells;
            cell[i] = (int)std::floor(at[i]);
        }
    }
};

/* Calls span(first, last, cell) for each run of pixels in one cell. */
template <class Fn>
void for_spans(const Axis &x, const Fn &span) {
    const int size = (int)x.cell.size();
    for (int from = 0; from < size;) {
        int to = from + 1;
        while (to < size && x.cell[to] == x.cell[from]) ++to;
        span(from, to, x.cell[from]);
        from = to;
    }
}

/* Eight directions as a table: the sine of a hashed angle would be libm's. */
void gradient(uint32_t h, float *gx, float *gy) {
    const float D = 0.70710678f;
    static const float G[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
                                   { D, D }, { -D, D }, { D, -D }, { -D, -D } };
    *gx = G[h & 7u][0];
    *gy = G[h & 7u][1];
}

enum class Shape { Value, Perlin, Ridged, Worley };

struct Lattice {
    int cx, cy;
    uint32_t seed;
    const Axis &x, &y;
};

void value_row(const Lattice &l, int row, float *out) {
    const int iy = l.y.cell[row], y0 = wrapi(iy, l.cy), y1 = wrapi(iy + 1, l.cy);
    const float ty = smooth5(l.y.at[row] - (float)iy);
    for_spans(l.x, [&](int from, int to, int ix) {
        const int x0 = wrapi(ix, l.cx), x1 = wrapi(ix + 1, l.cx);
        const float a = hash01(x0, y0, l.seed), b = hash01(x1, y0, l.seed);
        const float c = hash01(x0, y1, l.seed), d = hash01(x1, y1, l.seed);
        for (int x = from; x < to; ++x) {
            const float tx = smooth5(l.x.at[x] - (float)ix);
            out[x] = lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
        }
    });
}

void perlin_row(const Lattice &l, int row, float *out) {
    const int iy = l.y.cell[row];
    const float dy = l.y.at[row] - (float)iy, ty = smooth5(dy);
    for_spans(l.x, [&](int from, int to, int ix) {
        float gx[4], gy[4];
        for (int c = 0; c < 4; ++c)
            gradient(hash2(wrapi(ix + (c & 1), l.cx), wrapi(iy + (c >> 1), l.cy), l.seed), &gx[c], &gy[c]);
        for (int x = from; x < to; ++x) {
            const float dx = l.x.at[x] - (float)ix, tx = smooth5(dx);
            const float a = gx[0] * dx + gy[0] * dy, b = gx[1] * (dx - 1.0f) + gy[1] * dy;
            const float c = gx[2] * dx + gy[2] * (dy - 1.0f);
            const float d = gx[3] * (dx - 1.0f) + gy[3] * (dy - 1.0f);
            const float n = lerpf(lerpf(a, b, tx), lerpf(c, d, tx), ty);
            out[x] = clamp01(n * 0.7071068f + 0.5f);   /* +-1/sqrt2, centred */
        }
    });
}

/* The nine feature points around a span. The neighbour cell is wrapped for the
 * hash but not for the distance, which is what hides the seam. */
struct Feature { float x, y; uint32_t id; };

void features_around(const Lattice &l, int ix, int iy, float jitter, Feature *out) {
    for (int oy = -1; oy <= 1; ++oy)
        for (int ox = -1; ox <= 1; ++ox) {
            const uint32_t h = hash2(wrapi(ix + ox, l.cx), wrapi(iy + oy, l.cy), l.seed);
            const float px = 0.5f + (unit(h) - 0.5f) * jitter;
            const float py = 0.5f + (unit(hash_u32(h)) - 0.5f) * jitter;
            *out++ = Feature{ (float)(ix + ox) + px, (float)(iy + oy) + py, h };
        }
}

void worley_row(const Lattice &l, int row, float *out) {
    const float fy = l.y.at[row];
    for_spans(l.x, [&](int from, int to, int ix) {
        Feature f[9];
        features_around(l, ix, l.y.cell[row], 1.0f, f);
        for (int x = from; x < to; ++x) out[x] = 4.0f;
        for (const Feature &p : f)
            for (int x = from; x < to; ++x) {
                const float dx = p.x - l.x.at[x], dy = p.y - fy, d = dx * dx + dy * dy;
                out[x] = d < out[x] ? d : out[x];
            }
        for (int x = from; x < to; ++x) out[x] = clamp01(std::sqrt(out[x]));
    });
}

void octave_row(Shape shape, const Lattice &l, int row, float *out) {
    switch (shape) {
    case Shape::Value:  value_row(l, row, out); return;
    case Shape::Worley: worley_row(l, row, out); return;
    case Shape::Perlin: perlin_row(l, row, out); return;
    case Shape::Ridged:
        perlin_row(l, row, out);
        for (size_t x = 0; x < l.x.cell.size(); ++x) {
            const float crest = 1.0f - std::fabs(out[x] * 2.0f - 1.0f);
            out[x] = crest * crest;
        }
    }
}

Shape shape_of(const std::string &kind) {
    if (kind == "perlin") return Shape::Perlin;
    if (kind == "ridged") return Shape::Ridged;
    if (kind == "worley") return Shape::Worley;
    return Shape::Value;
}

} // namespace

void node_noise(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    const Shape shape = shape_of(kind_of(n));
    const int octaves = std::max(1, std::min(8, (int)param_of(n, "octaves")));
    const float gain = param_of(n, "gain"), lacunarity = param_of(n, "lacunarity");
    const uint32_t seed = g.seed + (uint32_t)param_of(n, "seed");
    int cells_x, cells_y;
    cell_counts(n, &cells_x, &cells_y);
    out.reset(N, 1);

    float norm = 0.0f, amp = 1.0f;
    for (int o = 0; o < octaves; ++o) { norm += amp; amp *= gain; }

    amp = 1.0f;
    for (int o = 0; o < octaves; ++o, amp *= gain) {
        /* whole cells per octave, or the tile stops matching itself */
        const float grow = powi(lacunarity, o);
        const int cx = cell_count((float)cells_x * grow), cy = cell_count((float)cells_y * grow);
        const Axis ax(N, cx), ay(N, cy);
        const Lattice lattice{ cx, cy, seed + (uint32_t)o * OCTAVE_SEED, ax, ay };
        daipar::for_rows(N, [&](int y) {
            std::vector<float> octave(N);
            octave_row(shape, lattice, y, octave.data());
            float *row = out.row(y);
            for (int x = 0; x < N; ++x) row[x] += octave[x] * amp;
        });
    }
    if (norm <= 0.0f) return;
    for (float &v : out.px) v /= norm;
}

void node_cells(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    const float jitter = clamp01(param_of(n, "jitter"));
    int cx, cy;
    cell_counts(n, &cx, &cy);
    const Axis ax(N, cx), ay(N, cy);
    const Lattice l{ cx, cy, g.seed + (uint32_t)param_of(n, "seed"), ax, ay };
    out.reset(N, 3);
    daipar::for_rows(N, [&](int y) {
        std::vector<float> near(N, 16.0f), second(N, 16.0f), id(N, 0.0f);
        for_spans(ax, [&](int from, int to, int ix) {
            Feature f[9];
            features_around(l, ix, ay.cell[y], jitter, f);
            for (const Feature &p : f) {
                const float shade = unit(hash_u32(p.id + 1u));
                for (int x = from; x < to; ++x) {
                    const float dx = p.x - ax.at[x], dy = p.y - ay.at[y], d = dx * dx + dy * dy;
                    const bool closest = d < near[x];
                    second[x] = closest ? near[x] : (d < second[x] ? d : second[x]);
                    id[x] = closest ? shade : id[x];
                    near[x] = closest ? d : near[x];
                }
            }
        });
        float *row = out.row(y);
        for (int x = 0; x < N; ++x) {
            const float f1 = std::sqrt(near[x]), f2 = std::sqrt(second[x]);
            row[x * 3] = clamp01(f1);
            row[x * 3 + 1] = clamp01(f2 - f1);
            row[x * 3 + 2] = id[x];
        }
    });
}

namespace {

/* Overlapping tongues in staggered rows. A scale hangs from the top of its row
 * and covers the start of the next one, so where several overlap the one from
 * the row further up is on top. */
struct ScaleShape {
    int   rows, cols;
    float length;        /* in rows  */
    float half_width;    /* in cols  */
    float point, bevel, tilt, keel, jitter;
    uint32_t seed;
};

struct ScaleHit { float height = 0, edge = 0, id = 0; };

/* Distance from the middle of the scale to its outline, 1 at the outline. The
 * upper part has straight sides, the lower third is round or pointed. */
float outline(const ScaleShape &s, float across, float along) {
    const float STRAIGHT = 0.4f;
    if (along <= STRAIGHT) return across;
    const float down = (along - STRAIGHT) / (1.0f - STRAIGHT);
    return lerpf(std::sqrt(across * across + down * down), across + down, s.point);
}

bool hit_scale(const ScaleShape &s, int row, float u, float v, ScaleHit *hit) {
    const float shift = (float)wrapi(row, 2) * 0.5f;
    const int nearest = (int)std::floor(u - shift);
    for (int col = nearest - 1; col <= nearest + 1; ++col) {
        const uint32_t h = hash2(wrapi(col, s.cols), wrapi(row, s.rows), s.seed);
        const float grow = 1.0f + (unit(h) - 0.5f) * s.jitter * 0.35f;
        const float centre = (float)col + 0.5f + shift + (unit(hash_u32(h)) - 0.5f) * s.jitter * 0.2f;
        const float across = std::fabs(u - centre) / (s.half_width * grow);
        const float along = (v - (float)row) / (s.length * grow);
        if (across >= 1.0f || along < 0.0f || along >= 1.0f) continue;
        const float q = outline(s, across, along);
        if (q >= 1.0f) continue;
        hit->edge = 1.0f - q;
        hit->id = unit(hash_u32(h + 1u));
        const float rim = smoothstep(0.0f, s.bevel, hit->edge);
        const float dome = 1.0f - across * across;
        const float ridge = s.keel * clamp01(1.0f - across * 5.0f) * (1.0f - along * 0.5f);
        const float body = lerpf(0.55f, 0.15f + 0.6f * along, s.tilt) + 0.18f * dome + 0.25f * ridge;
        hit->height = clamp01(body * lerpf(0.45f, 1.0f, rim) * (1.0f + (unit(h) - 0.5f) * s.jitter * 0.3f));
        return true;
    }
    return false;
}

} // namespace

void node_scales(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    ScaleShape s;
    /* an even number of rows, or the stagger does not meet itself */
    s.rows = std::max(2, (cell_count(param_of(n, "rows")) + 1) / 2 * 2);
    s.cols = cell_count(param_of(n, "cols"));
    s.length = 1.0f + std::max(0.1f, param_of(n, "overlap"));
    s.half_width = 0.5f * std::max(0.5f, param_of(n, "width"));
    s.point = clamp01(param_of(n, "point"));
    s.bevel = std::max(0.001f, param_of(n, "bevel"));
    s.tilt = clamp01(param_of(n, "tilt"));
    s.keel = clamp01(param_of(n, "keel"));
    s.jitter = clamp01(param_of(n, "jitter"));
    s.seed = g.seed + (uint32_t)param_of(n, "seed");
    out.reset(N, 3);
    daipar::for_rows(N, [&](int y) {
        const float v = ((float)y + 0.5f) / (float)N * (float)s.rows;
        const int last = (int)std::floor(v);
        const int first = last - (int)std::ceil(s.length * 1.2f);
        float *row = out.row(y);
        for (int x = 0; x < N; ++x) {
            const float u = ((float)x + 0.5f) / (float)N * (float)s.cols;
            ScaleHit hit;
            for (int r = first; r <= last && !hit_scale(s, r, u, v, &hit); ++r) {}
            row[x * 3] = hit.height;
            row[x * 3 + 1] = hit.edge;
            row[x * 3 + 2] = hit.id;
        }
    });
}

} // namespace daitex
