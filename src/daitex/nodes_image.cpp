/* A picture file as a node: a sign, a face, a photographed wall. */
#include "nodes.hpp"

#include "../dai_parallel.hpp"
#include "../gputex/picture.hpp"

#include <algorithm>

namespace daitex {

namespace {

const int PARTS = 4;                    /* r, g, b, alpha */

float light_of(float stored) {
    return stored <= 0.04045f ? stored / 12.92f : pow_pos((stored + 0.055f) / 1.055f, 2.4f);
}
float stored_of(float light) {
    return light <= 0.0031308f ? light * 12.92f : 1.055f * pow_pos(light, 1.0f / 2.4f) - 0.055f;
}

/* Where the picture lies along one axis, in pixels of the tile, before the whole
 * is laid `repeat` times side by side. */
struct Frame { float at, extent, tile, repeat; };

/* The source pixels one target pixel covers along an axis, with their shares.
 * A tent at least one pixel wide on both sides: bilinear when it enlarges, an
 * average when it shrinks. */
struct Reach { int first = 0; std::vector<float> share; };

Reach reach_of(int target, const Frame &frame, int source_size) {
    const float scale = (float)source_size / frame.extent, radius = std::max(1.0f, scale * frame.repeat);
    const float centre = (std::fmod(((float)target + 0.5f) * frame.repeat, frame.tile) - frame.at) * scale;
    Reach reach;
    if (centre < 0.0f || centre >= (float)source_size) return reach;      /* beside the picture */
    const int from = (int)std::floor(centre - radius), to = (int)std::floor(centre + radius);
    reach.first = std::max(0, from);
    reach.share.assign((size_t)(std::min(source_size - 1, to) - reach.first + 1), 0.0f);
    float sum = 0.0f;
    for (size_t i = 0; i < reach.share.size(); ++i) {
        const float away = std::fabs((float)(reach.first + (int)i) + 0.5f - centre);
        reach.share[i] = std::max(0.0f, 1.0f - away / radius);
        sum += reach.share[i];
    }
    for (float &s : reach.share) s /= sum;
    return reach;
}

std::vector<Reach> reaches(const Frame &frame, uint32_t tile, uint32_t source_size) {
    std::vector<Reach> all(tile);
    for (uint32_t i = 0; i < tile; ++i) all[i] = reach_of((int)i, frame, (int)source_size);
    return all;
}

/* What the bytes 0..255 are averaged as. */
std::vector<float> values_of(bool as_light) {
    std::vector<float> values(256);
    for (int i = 0; i < 256; ++i) values[(size_t)i] = as_light ? light_of((float)i / 255.0f) : (float)i / 255.0f;
    return values;
}

void add_to(float *sum, const float *pixel, float share) {
    for (int c = 0; c < PARTS; ++c) sum[c] += pixel[c] * share;
}

/* The picture's rows at the tile's width. Colours are weighted by their alpha,
 * so what a transparent pixel hides does not bleed into the edge. */
std::vector<float> fit_width(const gputex::Picture &p, const std::vector<Reach> &columns, bool as_light) {
    const std::vector<float> value = values_of(as_light);
    const size_t width = columns.size();
    std::vector<float> out(width * p.h * PARTS, 0.0f);
    daipar::for_rows((int)p.h, [&](int y) {
        const uint8_t *row = &p.rgba[(size_t)y * p.w * 4];
        for (size_t x = 0; x < width; ++x)
            for (size_t i = 0; i < columns[x].share.size(); ++i) {
                const uint8_t *px = row + ((size_t)columns[x].first + i) * 4;
                const float alpha = (float)px[3] / 255.0f;
                const float pixel[PARTS] = { value[px[0]] * alpha, value[px[1]] * alpha, value[px[2]] * alpha, alpha };
                add_to(&out[((size_t)y * width + x) * PARTS], pixel, columns[x].share[i]);
            }
    });
    return out;
}

} // namespace

void node_image(const Node &n, const NodeInputs &, const Graph &g, Image &out) {
    const std::string kind = kind_of(n);
    const bool as_light = kind == "colour", mask = kind == "alpha";
    const int size = (int)g.resolution;
    out.reset(g.resolution, mask ? 1 : 3);
    const gputex::Picture &picture = *n.picture;      /* parse() refuses an image without one */
    const float tile = (float)size, repeat = std::max(1.0f, std::round(param_of(n, "repeat")));
    const Frame across = { param_of(n, "x") * tile, param_of(n, "width") * tile, tile, repeat };
    const Frame down = { param_of(n, "y") * tile, param_of(n, "height") * tile, tile, repeat };
    if (across.extent <= 0.0f || down.extent <= 0.0f) return;
    const std::vector<float> narrow = fit_width(picture, reaches(across, g.resolution, picture.w), as_light);
    const std::vector<Reach> rows = reaches(down, g.resolution, picture.h);
    daipar::for_rows(size, [&](int y) {
        const Reach &reach = rows[(size_t)y];
        for (int x = 0; x < size; ++x) {
            float sum[PARTS] = {};
            for (size_t i = 0; i < reach.share.size(); ++i)
                add_to(sum, &narrow[(((size_t)reach.first + i) * (size_t)size + (size_t)x) * PARTS], reach.share[i]);
            float *px = out.row(y) + x * out.channels;
            if (mask) { px[0] = sum[3]; continue; }
            for (int c = 0; c < 3 && sum[3] > 0.0f; ++c) {
                const float v = clamp01(sum[c] / sum[3]);
                px[c] = as_light ? stored_of(v) : v;
            }
        }
    });
}

} // namespace daitex
