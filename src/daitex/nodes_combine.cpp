// Pixel by pixel arithmetic on one or two images.
#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

/* Calls fn(pixel) for every pixel, rows in parallel. */
template <class Fn>
void for_pixels(uint32_t size, const Fn &fn) {
    daipar::for_rows((int)size, [&](int y) {
        const size_t from = (size_t)y * size, to = from + size;
        for (size_t i = from; i < to; ++i) fn(i);
    });
}

struct Blend {
    const char *mode;
    float     (*apply)(float a, float b, float f);
};

const Blend BLENDS[] = {
    { "mix", [](float a, float b, float f) { return lerpf(a, b, f); } },
    { "add", [](float a, float b, float f) { return a + b * f; } },
    { "sub", [](float a, float b, float f) { return a - b * f; } },
    { "mul", [](float a, float b, float f) { return lerpf(a, a * b, f); } },
    { "min", [](float a, float b, float f) { return lerpf(a, a < b ? a : b, f); } },
    { "max", [](float a, float b, float f) { return lerpf(a, a > b ? a : b, f); } },
    { "screen", [](float a, float b, float f) { return lerpf(a, 1.0f - (1.0f - a) * (1.0f - b), f); } },
    { "overlay", [](float a, float b, float f) {
        return lerpf(a, a < 0.5f ? 2.0f * a * b : 1.0f - 2.0f * (1.0f - a) * (1.0f - b), f); } },
};

const Blend &blend_of(const std::string &mode) {
    for (const Blend &b : BLENDS) if (mode == b.mode) return b;
    return BLENDS[0];
}

} // namespace

void node_mix(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const float factor = param_of(n, "factor");
    const Blend &blend = blend_of(kind_of(n));
    out.reset(g.resolution, in.a.colour() || in.b.colour() ? 3 : 1);
    for_pixels(g.resolution, [&](size_t i) {
        const float f = in.fac.connected() ? in.fac.at(i) : factor;
        float *px = &out.px[i * out.channels];
        for (int c = 0; c < out.channels; ++c) px[c] = clamp01(blend.apply(in.a.at(i, c), in.b.at(i, c), f));
    });
}

/* Which of two heights is on top. `fac` (or "cover") says how much of the
 * second there is; the heights decide where: it fills the pits of the first
 * and leaves its peaks showing. */
void node_height_blend(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const float cover = param_of(n, "cover"), soft = std::max(0.01f, param_of(n, "soft"));
    out.reset(g.resolution, 3);
    for_pixels(g.resolution, [&](size_t i) {
        const float amount = clamp01(in.fac.connected() ? in.fac.at(i) : cover);
        const float ha = in.a.at(i), hb = in.b.at(i);
        const float lead = hb - ha + (2.0f * amount - 1.0f) * (1.0f + soft);
        const float mask = clamp01(lead / (2.0f * soft) + 0.5f);
        out.px[i * 3] = mask;
        out.px[i * 3 + 1] = lerpf(ha, hb, mask);
        out.px[i * 3 + 2] = 4.0f * mask * (1.0f - mask);
    });
}

void node_levels(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    const float lo = param_of(n, "in_min"), span = param_of(n, "in_max") - lo;
    const float out_lo = param_of(n, "out_min"), out_hi = param_of(n, "out_max");
    /* the photographer's convention: above 1 lifts the midtones */
    const float exponent = 1.0f / std::max(0.01f, param_of(n, "gamma"));
    out.reset(g.resolution, in.a.colour() ? 3 : 1);
    for_pixels(g.resolution, [&](size_t i) {
        for (int c = 0; c < out.channels; ++c) {
            float v = span != 0.0f ? clamp01((in.a.at(i, c) - lo) / span) : 0.0f;
            if (exponent != 1.0f) v = pow_pos(v, exponent);
            out.px[i * out.channels + c] = clamp01(lerpf(out_lo, out_hi, v));
        }
    });
}

void node_colorramp(const Node &n, const NodeInputs &in, const Graph &g, Image &out) {
    std::vector<Stop> stops = n.stops;
    if (stops.empty()) {
        Stop white;
        white.t = white.rgb[0] = white.rgb[1] = white.rgb[2] = 1.0f;
        stops = { Stop{}, white };
    }
    out.reset(g.resolution, 3);
    for_pixels(g.resolution, [&](size_t i) {
        const float v = clamp01(in.a.at(i));
        size_t s = 0;
        while (s + 1 < stops.size() && v > stops[s + 1].t) ++s;
        const Stop &lo = stops[s], &hi = stops[std::min(s + 1, stops.size() - 1)];
        const float span = hi.t - lo.t, f = span > 0.0f ? clamp01((v - lo.t) / span) : 0.0f;
        for (int c = 0; c < 3; ++c) out.px[i * 3 + c] = lerpf(lo.rgb[c], hi.rgb[c], f);
    });
}

} // namespace daitex
