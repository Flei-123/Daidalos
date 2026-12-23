// Drawn shapes: ramps, bricks, checkers, flat values.
#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

/* Fills a grey image from fn(u, v), u and v at the pixel centres. */
template <class Fn>
void paint(Image &out, uint32_t size, const Fn &fn) {
    out.reset(size, 1);
    daipar::for_rows((int)size, [&](int y) {
        float *row = out.row(y);
        const float v = ((float)y + 0.5f) / (float)size;
        for (uint32_t x = 0; x < size; ++x) row[x] = fn(((float)x + 0.5f) / (float)size, v);
    });
}

int at_least_one(float v) { return std::max(1, (int)v); }

float edge_distance(float t) { return t < 0.5f ? t : 1.0f - t; }

} // namespace

void node_gradient(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const float from = param_of(n, "from"), to = param_of(n, "to");
    const std::string kind = kind_of(n);
    if (kind == "y") return paint(out, g.resolution, [&](float, float v) { return lerpf(from, to, v); });
    if (kind == "diag")
        return paint(out, g.resolution, [&](float u, float v) { return lerpf(from, to, clamp01((u + v) * 0.5f)); });
    if (kind == "radial")
        return paint(out, g.resolution, [&](float u, float v) {
            const float dx = u - 0.5f, dy = v - 0.5f;
            return lerpf(from, to, clamp01(std::sqrt(dx * dx + dy * dy) * 2.0f));
        });
    paint(out, g.resolution, [&](float u, float) { return lerpf(from, to, u); });
}

void node_brick(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int rows = at_least_one(param_of(n, "rows")), cols = at_least_one(param_of(n, "cols"));
    const float half_gap = param_of(n, "gap") * 0.5f, shift = param_of(n, "shift");
    const float bevel = param_of(n, "bevel"), variation = param_of(n, "variation");
    paint(out, g.resolution, [&](float u, float v) {
        const float fy = v * (float)rows;
        const int row = (int)std::floor(fy);
        const float fx = (u + (float)wrapi(row, 2) * shift) * (float)cols;
        const int col = (int)std::floor(fx);
        /* distance to the nearest mortar line, in bricks */
        const float d = std::min(edge_distance(fx - (float)col), edge_distance(fy - (float)row));
        if (d <= half_gap) return 0.0f;
        const float face = d >= half_gap + bevel ? 1.0f : smooth5((d - half_gap) / bevel);
        const float shade = 1.0f - variation * hash01(wrapi(col, cols), wrapi(row, rows), g.seed + 7u);
        return clamp01(face * shade);
    });
}

void node_checker(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int rows = at_least_one(param_of(n, "rows")), cols = at_least_one(param_of(n, "cols"));
    paint(out, g.resolution, [&](float u, float v) {
        return (((int)(u * (float)cols) + (int)(v * (float)rows)) & 1) ? 1.0f : 0.0f;
    });
}

void node_const(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    if (!n.has_rgb) {
        const float value = param_of(n, "value");
        return paint(out, g.resolution, [&](float, float) { return value; });
    }
    out.reset(g.resolution, 3);
    for (size_t i = 0; i < out.px.size(); ++i) out.px[i] = n.rgb[i % 3];
}

} // namespace daitex
