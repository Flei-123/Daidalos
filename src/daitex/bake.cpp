#include "bake.hpp"

#include "nodes.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>

namespace daitex {

namespace {

const size_t KEEP = (size_t)-1;   /* an output still needs it */

/* The last node that reads each node: a 2048 px colour image is 48 MB, so each
 * one goes as soon as nobody needs it. 0 = never read, not even evaluated. */
std::vector<size_t> last_readers(const Graph &g) {
    std::vector<size_t> last(g.nodes.size(), 0);
    for (const Slot *s : g.outputs())
        if (s->input.used()) last[s->input.node] = KEEP;
    for (size_t i = g.nodes.size(); i-- > 0;) {
        if (!last[i]) continue;
        for (const Input &in : { g.nodes[i].a, g.nodes[i].b, g.nodes[i].fac })
            if (in.used()) last[in.node] = std::max(last[in.node], i);
    }
    return last;
}

View view_of(const std::vector<Image> &images, const Input &in) {
    return in.used() ? View(images[in.node], in.channel) : View();
}

void run_nodes(const Graph &g, std::vector<Image> &images) {
    const std::vector<size_t> last = last_readers(g);
    for (size_t i = 0; i < g.nodes.size(); ++i) {
        if (!last[i]) continue;
        const Node &n = g.nodes[i];
        const NodeInputs in = { view_of(images, n.a), view_of(images, n.b), view_of(images, n.fac) };
        const NodeType *type = find_node_type(n.type);
        /* an unknown type is a flat grey: parse() has warned about it */
        (type ? type->evaluate : node_const)(n, in, g, images[i]);
        for (size_t before = 0; before < i; ++before)
            if (last[before] == i) images[before].release();
    }
}

void fill(const Slot &slot, const std::vector<Image> &images, Field &out) {
    std::fill(out.flat, out.flat + 3, slot.value);
    if (!slot.input.used()) return;
    const View in = view_of(images, slot.input);
    out.image.reset(in.size, in.colour() ? 3 : 1);
    daipar::for_rows((int)in.size, [&](int y) {
        for (size_t i = (size_t)y * in.size, end = i + in.size; i < end; ++i)
            for (int c = 0; c < out.image.channels; ++c) out.image.px[i * out.image.channels + c] = in.at(i, c);
    });
}

/* The normal map a height gives at its real size: relief_m deep, tiling_m
 * wide - so the slope is right at every resolution. */
void normal_from_height(const Surface &s, Image &out) {
    const int N = (int)s.size;
    const float slope = s.relief_m * (float)N / s.tiling_m / 8.0f;   /* 8 = Sobel's weights */
    Node sobel;
    sobel.type = "normal";
    Param strength;
    strength.key = "strength";
    strength.value = slope;
    sobel.params.push_back(strength);
    Graph size_only;
    size_only.resolution = s.size;
    node_normal(sobel, NodeInputs{ View(s.height.image, 0), View(), View() }, size_only, out);
}

uint8_t to_byte(float v) { return (uint8_t)(int)(clamp01(v) * 255.0f + 0.5f); }

/* 128, 128, 255 exactly: (0.5, 0.5, 1) is the direction straight out. */
void set_flat_normal(Field &f) { f.flat[0] = f.flat[1] = 0.5f; f.flat[2] = 1.0f; }

void quantise(const Field &r, const Field &g, const Field &b, int cg, int cb, uint32_t size, std::vector<uint8_t> &out) {
    out.assign((size_t)size * size * 4, 255);
    daipar::for_rows((int)size, [&](int y) {
        for (size_t i = (size_t)y * size, end = i + size; i < end; ++i) {
            out[i * 4] = to_byte(r.at(i));
            out[i * 4 + 1] = to_byte(g.at(i, cg));
            out[i * 4 + 2] = to_byte(b.at(i, cb));
        }
    });
}

void quantise_colour(const Field &f, uint32_t size, std::vector<uint8_t> &out) { quantise(f, f, f, 1, 2, size, out); }

void quantise_alpha(const Field &opacity, uint32_t size, std::vector<uint8_t> &out) {
    daipar::for_rows((int)size, [&](int y) {
        for (size_t i = (size_t)y * size, end = i + size; i < end; ++i) out[i * 4 + 3] = to_byte(opacity.at(i));
    });
}

/* Colours are stored about as the square root of their light. */
float light_of(const Field &colour, size_t i) {
    const float r = colour.at(i, 0), g = colour.at(i, 1), b = colour.at(i, 2);
    return 0.2126f * r * r + 0.7152f * g * g + 0.0722f * b * b;
}

double mean_light(const Field &colour, uint32_t size) {
    const size_t count = colour.is_flat() ? 1 : (size_t)size * size;
    double sum = 0;
    for (size_t i = 0; i < count; ++i) sum += light_of(colour, i);
    return sum / (double)count;
}

/* The lean of the normal map, and the light of the base colour against its own
 * average: 0.5 everywhere is a detail map that changes nothing. */
void quantise_detail(const Surface &s, std::vector<uint8_t> &out) {
    const float mean = (float)mean_light(s.base_color, s.size), half = mean > 0.0f ? 0.5f / mean : 0.0f;
    out.assign((size_t)s.size * s.size * 4, 255);
    daipar::for_rows((int)s.size, [&](int y) {
        for (size_t i = (size_t)y * s.size, end = i + s.size; i < end; ++i) {
            out[i * 4] = to_byte(s.normal.at(i, 0));
            out[i * 4 + 1] = to_byte(s.normal.at(i, 1));
            out[i * 4 + 2] = to_byte(half > 0.0f ? light_of(s.base_color, i) * half : 0.5f);
        }
    });
}

} // namespace

bool evaluate(const Graph &g, Surface *out) {
    if (!out || g.nodes.empty()) return false;
    std::vector<Image> images(g.nodes.size());
    run_nodes(g, images);
    *out = Surface();
    out->size = g.resolution;
    out->tiling_m = g.tiling_m;
    out->relief_m = g.relief_m;
    out->glows = g.glows();
    fill(g.base_color, images, out->base_color);
    fill(g.occlusion, images, out->occlusion);
    fill(g.opacity, images, out->opacity);
    fill(g.roughness, images, out->roughness);
    fill(g.metallic, images, out->metallic);
    fill(g.height, images, out->height);
    fill(g.emissive, images, out->emissive);
    fill(g.normal, images, out->normal);
    set_flat_normal(out->normal);
    if (!g.normal.is_node && !out->height.is_flat() && g.relief_m > 0.0f)
        normal_from_height(*out, out->normal.image);
    return true;
}

bool bake(const Graph &g, Bake *out) {
    Surface s;
    if (!out || !evaluate(g, &s)) return false;
    *out = Bake();
    out->size = s.size;
    if (g.detail) {
        quantise_detail(s, out->detail);
        return true;
    }
    quantise_colour(s.base_color, s.size, out->base_color);
    quantise_alpha(s.opacity, s.size, out->base_color);
    quantise(s.occlusion, s.roughness, s.metallic, 0, 0, s.size, out->orm);
    quantise_colour(s.normal, s.size, out->normal);
    if (s.glows) quantise_colour(s.emissive, s.size, out->emissive);
    return true;
}

} // namespace daitex
