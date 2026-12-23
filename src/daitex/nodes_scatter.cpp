// Single pieces strewn over the tile: needles, leaves, chips. Every piece is
// drawn whole, the topmost one wins.
#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

struct Piece {
    float x, y;               /* middle, in pixels         */
    float ax, ay;             /* unit vector along it      */
    float half_length, half_width;
    float depth, id;
};

/* Half the width at `t` along the piece, -1 at its foot, 1 at its tip. */
float needle_outline(float t) { return t < 0.0f ? 1.0f : 1.0f - t * t * t; }
float leaf_outline(float t) { return 1.0f - t * t; }
float chip_outline(float t) { return std::sqrt(1.0f - t * t); }

using Outline = float (*)(float);
Outline outline_of(const std::string &kind) {
    if (kind == "leaf") return leaf_outline;
    if (kind == "chip") return chip_outline;
    return needle_outline;
}

/* A direction within `spread` of +v, without a sine: a point on the circle
 * from the tangent of half its angle. A spread of 1 is every direction. */
void direction(float spread, uint32_t h, float *ax, float *ay) {
    const float t = (unit(h) * 2.0f - 1.0f) * spread, scale = 1.0f / (1.0f + t * t);
    const float flip = spread >= 1.0f && (h & 1u) ? -1.0f : 1.0f;
    *ax = 2.0f * t * scale * flip;
    *ay = (1.0f - t * t) * scale * flip;
}

std::vector<Piece> strew(const Node &n, const Graph &g) {
    const int cells = std::max(1, (int)param_of(n, "cells")), density = std::max(1, (int)param_of(n, "density"));
    const float cell = (float)g.resolution / (float)cells;
    const float length = std::min(param_of(n, "length") * cell, (float)g.resolution * 0.9f);
    const float width = param_of(n, "width"), spread = clamp01(param_of(n, "spread"));
    const uint32_t seed = g.seed + (uint32_t)param_of(n, "seed");
    std::vector<Piece> pieces;
    for (int cy = 0; cy < cells; ++cy)
        for (int cx = 0; cx < cells; ++cx)
            for (int i = 0; i < density; ++i) {
                uint32_t h = hash2(cx, cy, seed + (uint32_t)i * 977u);
                auto next = [&h] { h = hash_u32(h + 0x9E3779B1u); return h; };
                Piece p;
                p.x = ((float)cx + unit(next())) * cell;
                p.y = ((float)cy + unit(next())) * cell;
                direction(spread, next(), &p.ax, &p.ay);
                const float scale = 0.7f + 0.6f * unit(next());
                p.half_length = std::max(1.0f, length * scale * 0.5f);
                p.half_width = std::max(0.75f, p.half_length * width);
                p.depth = unit(next());
                p.id = unit(next());
                pieces.push_back(p);
            }
    return pieces;
}

/* Which pieces touch each row, so that a row only looks at its own. */
struct Crossing { int piece; int row; };   /* row before wrapping */

std::vector<std::vector<Crossing>> crossings(const std::vector<Piece> &pieces, int size) {
    std::vector<std::vector<Crossing>> rows(size);
    for (size_t i = 0; i < pieces.size(); ++i) {
        const Piece &p = pieces[i];
        const float reach = std::fabs(p.ay) * p.half_length + std::fabs(p.ax) * p.half_width;
        for (int y = (int)std::floor(p.y - reach); y <= (int)std::ceil(p.y + reach); ++y)
            rows[wrapi(y, size)].push_back(Crossing{ (int)i, y });
    }
    return rows;
}

void draw_row(const Piece &p, int y, int size, Outline outline, std::vector<float> &top, float *row) {
    const float reach = std::fabs(p.ax) * p.half_length + std::fabs(p.ay) * p.half_width;
    const float dy = (float)y + 0.5f - p.y;
    for (int x = (int)std::floor(p.x - reach); x <= (int)std::ceil(p.x + reach); ++x) {
        const float dx = (float)x + 0.5f - p.x;
        const float t = (dx * p.ax + dy * p.ay) / p.half_length;
        if (t <= -1.0f || t >= 1.0f) continue;
        const float across = std::fabs(dx * p.ay - dy * p.ax) / (p.half_width * outline(t) + 1e-6f);
        if (across >= 1.0f) continue;
        const int at = wrapi(x, size);
        if (p.depth <= top[at]) continue;
        top[at] = p.depth;
        const float round = std::sqrt(1.0f - across * across);
        row[at * 3] = clamp01(0.15f + 0.55f * p.depth + 0.3f * round);
        row[at * 3 + 1] = 1.0f - across;
        row[at * 3 + 2] = p.id;
    }
}

} // namespace

void node_scatter(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const int N = (int)g.resolution;
    const std::vector<Piece> pieces = strew(n, g);
    const std::vector<std::vector<Crossing>> rows = crossings(pieces, N);
    const Outline outline = outline_of(kind_of(n));
    out.reset(N, 3);
    daipar::for_rows(N, [&](int y) {
        std::vector<float> top(N, -1.0f);
        for (const Crossing &c : rows[y]) draw_row(pieces[c.piece], c.row, N, outline, top, out.row(y));
    });
}

} // namespace daitex
