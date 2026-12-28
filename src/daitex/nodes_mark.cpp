// Marks: single shapes on an empty tile, for signs, stains and tracks.
#include "nodes.hpp"

#include "../dai_parallel.hpp"
#include "../font/font_data.hpp"

#include <algorithm>

namespace daitex {

namespace {

/* Distance to a box with round corners, below 0 inside. */
float box_distance(float x, float y, float half_w, float half_h, float round) {
    const float dx = std::fabs(x) - half_w + round, dy = std::fabs(y) - half_h + round;
    const float ox = std::max(dx, 0.0f), oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - round;
}

/* Tip up, base down, filling the box. */
float triangle_distance(float x, float y, float half_w, float half_h, float round) {
    const float side = std::sqrt(half_w * half_w + 4.0f * half_h * half_h);
    const float flank = (std::fabs(x) * 2.0f * half_h - (y + half_h) * half_w) / side;
    const float base = y - half_h;
    /* Sharp sides moved in by `round`, and a round join where two of them meet. */
    const float a = std::max(flank + round, 0.0f), b = std::max(base + round, 0.0f);
    return a > 0.0f && b > 0.0f ? std::sqrt(a * a + b * b) - round : std::max(flank, base);
}

float ellipse_distance(float x, float y, float half_w, float half_h) {
    const float reach = std::sqrt(x * x / (half_w * half_w) + y * y / (half_h * half_h));
    return (reach - 1.0f) * std::min(half_w, half_h);
}

struct Run { float x, top, length, half, id; };

std::vector<Run> make_runs(const Node &n, const Graph &g) {
    const int count = std::max(1, (int)param_of(n, "count"));
    const float length = param_of(n, "length"), width = param_of(n, "width"), uneven = param_of(n, "uneven");
    const float spread = param_of(n, "spread"), top = param_of(n, "top");
    const uint32_t seed = g.seed + (uint32_t)param_of(n, "seed");
    std::vector<Run> runs;
    for (int i = 0; i < count; ++i) {
        const auto random = [&](int k) { return hash01(i, k, seed); };
        Run r;
        r.x = 0.5f + (((float)i + 0.15f + 0.7f * random(0)) / (float)count - 0.5f) * spread;
        r.top = top;
        r.length = length * lerpf(1.0f, 0.15f + 0.85f * random(1), uneven);
        r.half = width * 0.5f * lerpf(1.0f, 0.35f + 0.65f * random(2), uneven);
        r.id = random(3);
        runs.push_back(r);
    }
    return runs;
}

struct RunStyle { float wander, bulb, taper; uint32_t seed; };

/* A slow sideways drift: smooth steps between a few random places along the run. */
float drift(const Run &r, float along, uint32_t seed) {
    const float steps = 5.0f, at = along * steps, cell = std::floor(at);
    const int row = (int)(r.id * 65536.0f);
    const float a = hash01(row, (int)cell, seed) - 0.5f, b = hash01(row, (int)cell + 1, seed) - 0.5f;
    return lerpf(a, b, smooth5(at - cell));
}

/* How deep a pixel lies in a run: 0 outside, 1 on its spine. */
float depth_in(const Run &r, float u, float v, const RunStyle &style, float *along) {
    const float t = (v - r.top) / r.length;
    if (t < -r.half / r.length || t > 1.0f) return 0.0f;
    *along = clamp01(t);
    const float half = r.half * lerpf(1.0f, 1.0f - style.taper, *along);
    const float dx = std::fabs(u - r.x - drift(r, *along, style.seed) * style.wander);
    /* The drop hangs in the end, wider than the run above it. */
    const float drop = r.half * (1.0f - style.taper) * (1.0f + style.bulb), dy = v - (r.top + r.length - drop);
    const float in_drop = 1.0f - std::sqrt(dx * dx + dy * dy) / drop;
    const float in_run = dy > 0.0f ? 0.0f : 1.0f - dx / std::max(half, 1e-5f);
    return clamp01(std::max(in_run, in_drop));
}

/* A word's letters, placed in pixels of the tile. */
struct Setting {
    const dai_font *font;
    float scale, tracking;        /* pixels per font unit, pixels between letters */
};

float row_length(const Setting &s, const std::vector<uint32_t> &row) {
    float x = 0;
    for (size_t i = 0; i < row.size(); ++i) {
        if (i) x += (float)daifont::pair_adjustment(s.font, row[i - 1], row[i]) * s.scale + s.tracking;
        x += (float)daifont::advance_of(s.font, row[i]) * s.scale;
    }
    return x;
}

/* The outlines of one row from x, standing on `base`; y goes up as in the font. */
void set_row(const Setting &s, const std::vector<uint32_t> &row, float x, float base, std::vector<daifont::Contour> &out) {
    for (size_t i = 0; i < row.size(); ++i) {
        if (i) x += (float)daifont::pair_adjustment(s.font, row[i - 1], row[i]) * s.scale + s.tracking;
        std::vector<daifont::Contour> letter;
        daifont::contours_of(s.font, row[i], letter);
        for (daifont::Contour &c : letter) {
            for (daifont::Point &p : c.pts) { p.x = p.x * s.scale + x; p.y = p.y * s.scale + base; }
            out.push_back(std::move(c));
        }
        x += (float)daifont::advance_of(s.font, row[i]) * s.scale;
    }
}

std::vector<std::vector<uint32_t>> rows_of(const dai_font *font, const std::string &text) {
    std::vector<std::vector<uint32_t>> rows(1);
    uint32_t at = 0;
    while (const uint32_t cp = dai_utf8_next(text.c_str(), &at)) {
        if (cp == '\n') rows.emplace_back();
        else rows.back().push_back(daifont::glyph_index(font, cp));
    }
    return rows;
}

} // namespace

void node_patch(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const float cx = param_of(n, "x"), cy = param_of(n, "y");
    const float half_w = std::max(param_of(n, "width") * 0.5f, 1e-4f), half_h = std::max(param_of(n, "height") * 0.5f, 1e-4f);
    const float round = std::min(param_of(n, "round"), std::min(half_w, half_h));
    const float soft = std::max(param_of(n, "soft"), 1.0f / (float)g.resolution);
    const std::string kind = kind_of(n);
    paint(out, g.resolution, [&](float u, float v) {
        const float x = u - cx, y = v - cy;
        const float d = kind == "ellipse"    ? ellipse_distance(x, y, half_w, half_h)
                        : kind == "triangle" ? triangle_distance(x, y, half_w, half_h, round)
                                             : box_distance(x, y, half_w, half_h, round);
        return 1.0f - smoothstep(-0.5f * soft, 0.5f * soft, d);
    });
}

void node_runs(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const std::vector<Run> runs = make_runs(n, g);
    const RunStyle style = { param_of(n, "wander"), param_of(n, "bulb"), param_of(n, "taper"),
                             g.seed + (uint32_t)param_of(n, "seed") + 71u };
    const float size = (float)g.resolution;
    out.reset(g.resolution, 3);
    daipar::for_rows((int)g.resolution, [&](int y) {
        float *px = out.row(y);
        for (uint32_t x = 0; x < g.resolution; ++x, px += 3)
            for (const Run &r : runs) {
                float along = 0;
                const float depth = depth_in(r, ((float)x + 0.5f) / size, ((float)y + 0.5f) / size, style, &along);
                if (depth <= px[0]) continue;
                px[0] = depth;
                px[1] = along;
                px[2] = r.id;
            }
    });
}

void node_text(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    out.reset(g.resolution, 1);
    const dai_font *font = n.font.get();
    if (!font) return;
    const int size = (int)g.resolution;
    const float height = param_of(n, "height") * (float)size;
    const Setting setting = { font, height / (float)daifont::capital_height(font), param_of(n, "tracking") * height };
    const std::vector<std::vector<uint32_t>> rows = rows_of(font, n.text);
    const float step = param_of(n, "leading") * height;
    /* The fill counts y from the bottom, the tile's v from the top. */
    float base = (1.0f - param_of(n, "y")) * (float)size + ((float)(rows.size() - 1) * step - height) * 0.5f;
    std::vector<daifont::Contour> contours;
    for (const std::vector<uint32_t> &row : rows) {
        set_row(setting, row, param_of(n, "x") * (float)size - row_length(setting, row) * 0.5f, base, contours);
        base -= step;
    }
    std::vector<uint8_t> covered;
    daifont::rasterise(contours, size, size, 0, 0, covered);
    for (size_t i = 0; i < out.px.size() && i < covered.size(); ++i) out.px[i] = (float)covered[i] / 255.0f;
}

} // namespace daitex
