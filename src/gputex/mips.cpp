#include "mips.hpp"

#include "../dai_parallel.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace gputex {

namespace {

float light_of(int stored) {
    const float v = (float)stored / 255.0f;
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}

const std::array<float, 256> &light_table() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> t;
        for (int i = 0; i < 256; ++i) t[(size_t)i] = light_of(i);
        return t;
    }();
    return table;
}

/* A stored value at most two below the nearest one, by how bright it is. */
const int NEARLY = 4096;

const std::array<uint8_t, NEARLY + 1> &nearly_stored() {
    static const std::array<uint8_t, NEARLY + 1> made = [] {
        std::array<uint8_t, NEARLY + 1> t;
        const std::array<float, 256> &table = light_table();
        size_t v = 0;
        for (size_t i = 0; i <= NEARLY; ++i) {
            while (v < 255 && table[v + 1] <= (float)i / (float)NEARLY) ++v;
            t[i] = (uint8_t)v;
        }
        return t;
    }();
    return made;
}

uint8_t stored_light(float light) {
    const std::array<float, 256> &table = light_table();
    size_t v = nearly_stored()[(size_t)(std::min(std::max(light, 0.0f), 1.0f) * (float)NEARLY)];
    while (v < 255 && table[v + 1] - light <= light - table[v]) ++v;
    return (uint8_t)v;
}

uint8_t to_byte(float v) { return (uint8_t)(std::min(std::max(v, 0.0f), 255.0f) + 0.5f); }

void average_colour(const uint8_t *const from[4], uint8_t *to) {
    const std::array<float, 256> &table = light_table();
    for (int c = 0; c < 3; ++c) {
        float sum = 0;
        for (int i = 0; i < 4; ++i) sum += table[from[i][c]];
        to[c] = stored_light(sum * 0.25f);
    }
    to[3] = (uint8_t)((from[0][3] + from[1][3] + from[2][3] + from[3][3] + 2) / 4);
}

void average_covered(const uint8_t *const from[4], uint8_t *to) {
    const std::array<float, 256> &table = light_table();
    const int alpha = from[0][3] + from[1][3] + from[2][3] + from[3][3];
    average_colour(from, to);
    if (!alpha) return;
    for (int c = 0; c < 3; ++c) {
        float sum = 0;
        for (int i = 0; i < 4; ++i) sum += table[from[i][c]] * (float)from[i][3];
        to[c] = stored_light(sum / (float)alpha);
    }
}

void average_data(const uint8_t *const from[4], uint8_t *to) {
    for (int c = 0; c < 4; ++c) to[c] = (uint8_t)((from[0][c] + from[1][c] + from[2][c] + from[3][c] + 2) / 4);
}

void average_normal(const uint8_t *const from[4], uint8_t *to) {
    average_data(from, to);
    float n[3], square = 0;
    for (int c = 0; c < 3; ++c) {
        n[c] = (float)(from[0][c] + from[1][c] + from[2][c] + from[3][c]) / 510.0f - 1.0f;
        square += n[c] * n[c];
    }
    if (square < 1e-6f) return;
    for (int c = 0; c < 3; ++c) to[c] = to_byte((n[c] / std::sqrt(square) * 0.5f + 0.5f) * 255.0f);
}

using Histogram = std::array<size_t, 256>;

const int HALF = 128;                 /* where a cutout is cut, unless its material says otherwise */

Histogram alphas(const uint8_t *rgba, size_t bytes) {
    Histogram count{};
    for (size_t i = 3; i < bytes; i += 4) ++count[rgba[i]];
    return count;
}

/* Leaves are nearly all there or not there; glass and soft glows are not. */
bool is_cutout(const Histogram &alpha, size_t pixels) {
    size_t clear = 0, solid = 0;
    for (int a = 0; a < 32; ++a) { clear += alpha[(size_t)a]; solid += alpha[(size_t)(255 - a)]; }
    return clear > 0 && solid > 0 && (clear + solid) * 10 >= pixels * 9;
}

/* The alpha above which about `share` of the pixels lie, at least one of them:
 * the last levels have only a handful, and with none solid a far tree is gone. */
int threshold_for(const Histogram &alpha, size_t pixels, double share) {
    int best = 1;
    double miss = 1;
    size_t above = 0;
    for (int a = 255; a > 0; --a) {
        above += alpha[(size_t)a];
        const double off = std::fabs((double)above / (double)pixels - share);
        if (above > 0 && off < miss) { miss = off; best = a; }
    }
    return best;
}

/* `cut` goes to HALF, while 0 and 255 stay: a leaf that covers the whole pixel
 * must not end on the cut itself, where compression makes holes in it. */
uint8_t moved(int alpha, int cut) {
    if (alpha < cut) return (uint8_t)(alpha * HALF / cut);
    return (uint8_t)(255 - (255 - alpha) * (255 - HALF) / std::max(255 - cut, 1));
}

/* Averaging thins narrow leaves out until none of them passes the cut, and a
 * tree goes bald in the distance. Every level keeps the share of the first. */
void keep_coverage(TextureData &t) {
    const size_t pixels = t.levels[0].size / 4;
    const Histogram full = alphas(t.level(0), t.levels[0].size);
    if (!is_cutout(full, pixels)) return;
    size_t solid = 0;
    for (int a = HALF; a < 256; ++a) solid += full[(size_t)a];
    for (size_t i = 1; i < t.levels.size(); ++i) {
        uint8_t *px = t.level(i);
        const size_t bytes = t.levels[i].size;
        const int cut = threshold_for(alphas(px, bytes), bytes / 4, (double)solid / (double)pixels);
        for (size_t k = 3; k < bytes; k += 4) px[k] = moved(px[k], cut);
    }
}

/* The four pixels under each one of the next level, averaged by `average`. */
template <void (*average)(const uint8_t *const from[4], uint8_t *to)>
void halve(const uint8_t *source, const Level &from, uint8_t *target, const Level &to) {
    daipar::for_rows((int)to.h, [&](int y) {
        const uint32_t y0 = std::min((uint32_t)y * 2, from.h - 1), y1 = std::min(y0 + 1, from.h - 1);
        const uint8_t *const upper = source + (size_t)y0 * from.w * 4, *const lower = source + (size_t)y1 * from.w * 4;
        for (uint32_t x = 0; x < to.w; ++x) {
            const size_t x0 = std::min(x * 2, from.w - 1), x1 = std::min((uint32_t)x0 + 1, from.w - 1);
            const uint8_t *const four[4] = { upper + x0 * 4, upper + x1 * 4, lower + x0 * 4, lower + x1 * 4 };
            average(four, target + ((size_t)y * to.w + x) * 4);
        }
    }, 32);
}

} // namespace

TextureData build_mips(const uint8_t *rgba, uint32_t w, uint32_t h, Content content) {
    auto *const next = content == Content::COLOUR ? halve<average_colour>
                     : content == Content::COVERED ? halve<average_covered>
                     : content == Content::NORMAL ? halve<average_normal> : halve<average_data>;
    TextureData out;
    out.srgb = content == Content::COLOUR || content == Content::COVERED;
    for (uint32_t lw = w, lh = h; ; lw = std::max(1u, lw / 2), lh = std::max(1u, lh / 2)) {
        out.add_level(lw, lh);
        if (lw == 1 && lh == 1) break;
    }
    std::memcpy(out.level(0), rgba, out.levels[0].size);
    for (size_t i = 1; i < out.levels.size(); ++i) next(out.level(i - 1), out.levels[i - 1], out.level(i), out.levels[i]);
    if (content == Content::COLOUR) keep_coverage(out);
    return out;
}

} // namespace gputex
