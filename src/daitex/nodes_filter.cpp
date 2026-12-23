// Nodes that look at a pixel's surroundings. Everything wraps: a filter that
// stops at the edge puts a seam on a tile that had none.
#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

/* A radius in pixels. "size" is a share of the tile and gives the same look at
 * every resolution; "radius" is in pixels, for graphs drawn at one. */
int radius_of(const Node &n, uint32_t size) {
    const float share = param_of(n, "size");
    const int r = share > 0.0f ? (int)(share * (float)size + 0.5f) : (int)param_of(n, "radius");
    return std::max(0, std::min((int)size / 2 - 1, r));
}

/* Running box sums over one line. Doubles, so that adding and taking away
 * thousands of floats leaves no drift that would show in 8 bits. */
void box_line(const float *in, float *out, int count, int step, int radius) {
    const double inverse = 1.0 / (double)(radius * 2 + 1);
    double sum = 0;
    for (int d = -radius; d <= radius; ++d) sum += in[(size_t)wrapi(d, count) * step];
    for (int i = 0; i < count; ++i) {
        out[(size_t)i * step] = (float)(sum * inverse);
        const int leaving = i - radius < 0 ? i - radius + count : i - radius;
        const int entering = i + radius + 1 >= count ? i + radius + 1 - count : i + radius + 1;
        sum += (double)in[(size_t)entering * step] - (double)in[(size_t)leaving * step];
    }
}

/* Columns are blurred a whole row at a time: the same sums, but walking memory
 * in order. Each worker keeps its own running sums for a band of columns. */
void box_columns(const Image &in, Image &out, int radius) {
    const int size = (int)in.size, width = size * in.channels, BAND = 256;
    const double inverse = 1.0 / (double)(radius * 2 + 1);
    daipar::for_rows((width + BAND - 1) / BAND, [&](int band) {
        const int from = band * BAND, to = std::min(width, from + BAND);
        std::vector<double> sum(to - from, 0.0);
        for (int d = -radius; d <= radius; ++d) {
            const float *row = &in.px[(size_t)wrapi(d, size) * width];
            for (int x = from; x < to; ++x) sum[x - from] += row[x];
        }
        for (int y = 0; y < size; ++y) {
            float *dst = &out.px[(size_t)y * width];
            const float *leaving = &in.px[(size_t)wrapi(y - radius, size) * width];
            const float *entering = &in.px[(size_t)wrapi(y + radius + 1, size) * width];
            for (int x = from; x < to; ++x) {
                dst[x] = (float)(sum[x - from] * inverse);
                sum[x - from] += (double)entering[x] - (double)leaving[x];
            }
        }
    }, 1);
}

void blur(Image &im, int radius, int passes) {
    if (radius < 1) return;
    Image half;
    half.reset(im.size, im.channels);
    for (int p = 0; p < passes; ++p) {
        daipar::for_rows((int)im.size, [&](int y) {
            for (int c = 0; c < im.channels; ++c)
                box_line(im.row(y) + c, half.row(y) + c, (int)im.size, im.channels, radius);
        });
        box_columns(half, im, radius);
    }
}

void copy(const View &in, Image &out, uint32_t size) {
    out.reset(size, in.colour() ? 3 : 1);
    daipar::for_rows((int)size, [&](int y) {
        float *row = out.row(y);
        for (uint32_t x = 0; x < size; ++x)
            for (int c = 0; c < out.channels; ++c) row[x * out.channels + c] = in.at((size_t)y * size + x, c);
    });
}

} // namespace

void node_blur(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    copy(in.a, out, g.resolution);
    blur(out, radius_of(n, g.resolution), std::max(1, std::min(4, (int)param_of(n, "passes"))));
}

/* Moves the image about by a field: grey 0.5 stays, 0 and 1 move by half of
 * "strength" tiles. One field drives both directions; the second reads it from
 * somewhere else, or everything would slide along the diagonal. */
void node_warp(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    const float reach = param_of(n, "strength") * (float)N;
    const int far_x = N * 3 / 8, far_y = N * 5 / 8;
    out.reset(N, in.a.colour() ? 3 : 1);
    daipar::for_rows(N, [&](int y) {
        float *row = out.row(y);
        for (int x = 0; x < N; ++x) {
            const float dx = in.b.connected() ? in.b.wrapped(x, y) - 0.5f : 0.0f;
            const float dy = in.b.connected() ? in.b.wrapped(x + far_x, y + far_y) - 0.5f : 0.0f;
            const float sx = (float)x + 0.5f + dx * reach, sy = (float)y + 0.5f + dy * reach;
            for (int c = 0; c < out.channels; ++c) row[x * out.channels + c] = in.a.bilinear(sx, sy, c);
        }
    });
}

/* Where a height sticks out of its surroundings, or lies below them: worn
 * edges, dirt in the grooves. */
void node_edges(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const uint32_t N = g.resolution;
    const std::string kind = kind_of(n);
    const float strength = param_of(n, "strength") * (kind == "inner" ? -1.0f : 1.0f);
    Image smooth;
    copy(in.a, smooth, N);
    blur(smooth, std::max(1, radius_of(n, N)), 2);
    out.reset(N, 1);
    const View around(smooth, 0);
    daipar::for_rows((int)N, [&](int y) {
        for (size_t i = (size_t)y * N, end = i + N; i < end; ++i) {
            const float v = (in.a.at(i) - around.at(i)) * strength;
            out.px[i] = clamp01(kind == "both" ? std::fabs(v) : v);
        }
    });
}

/* Sobel, +Y up as glTF wants it. A flat height is exactly (0.5, 0.5, 1). */
void node_normal(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    const float strength = param_of(n, "strength");
    out.reset(N, 3);
    daipar::for_rows(N, [&](int y) {
        float *row = out.row(y);
        for (int x = 0; x < N; ++x) {
            float h[3][3];
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i) h[j][i] = in.a.wrapped(x + i - 1, y + j - 1);
            const float gx = (h[0][2] + 2.0f * h[1][2] + h[2][2]) - (h[0][0] + 2.0f * h[1][0] + h[2][0]);
            const float gy = (h[2][0] + 2.0f * h[2][1] + h[2][2]) - (h[0][0] + 2.0f * h[0][1] + h[0][2]);
            const float nx = -gx * strength, ny = gy * strength;
            const float inverse = 1.0f / std::sqrt(nx * nx + ny * ny + 1.0f);
            row[x * 3] = clamp01(nx * inverse * 0.5f + 0.5f);
            row[x * 3 + 1] = clamp01(ny * inverse * 0.5f + 0.5f);
            row[x * 3 + 2] = clamp01(inverse * 0.5f + 0.5f);
        }
    });
}

/* Eight directions, four steps: fixed, because a random sample pattern is a
 * random texture. */
void node_ao(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    static const int DIR[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } };
    const int N = (int)g.resolution, STEPS = 4;
    const int radius = std::max(1, radius_of(n, g.resolution));
    const float strength = param_of(n, "strength");
    out.reset(N, 1);
    daipar::for_rows(N, [&](int y) {
        float *row = out.row(y);
        for (int x = 0; x < N; ++x) {
            const float here = in.a.wrapped(x, y);
            float blocked = 0.0f;
            for (const int *d : DIR)
                for (int s = 1; s <= STEPS; ++s) {
                    const float rise = in.a.wrapped(x + d[0] * radius * s / STEPS, y + d[1] * radius * s / STEPS) - here;
                    if (rise > 0.0f) blocked += rise / (float)s;
                }
            row[x] = clamp01(1.0f - blocked / 32.0f * strength * 8.0f);
        }
    });
}

} // namespace daitex
