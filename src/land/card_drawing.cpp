#include "card_drawing.hpp"

#include "dai_parallel.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace dailand {
namespace {

const uint32_t FINE = 2;                // samples per pixel and side
const uint32_t SIDE_LENGTH = PICTURE * FINE;
const uint32_t SHOWN = 8;               // samples per side that become one pixel where cards are seen

// Looked up: every sample of every leaf asks.
float to_linear(uint8_t c) {
    static const std::array<float, 256> TABLE = [] {
        std::array<float, 256> table{};
        for (size_t i = 0; i < table.size(); ++i) {
            const float s = (float)i / 255.0f;
            table[i] = s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
        }
        return table;
    }();
    return TABLE[c];
}

uint8_t to_srgb(float c) {
    c = std::min(std::max(c, 0.0f), 1.0f);
    const float s = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return (uint8_t)std::lround(s * 255.0f);
}

uint8_t to_unorm(float n) { return (uint8_t)std::lround((n * 0.5f + 0.5f) * 255.0f); }

dai_vec3 sum(const dai_vec3 &a, const dai_vec3 &b) { return dai_vec3{ a.x + b.x, a.y + b.y, a.z + b.z }; }
dai_vec3 times(const dai_vec3 &a, float k) { return dai_vec3{ a.x * k, a.y * k, a.z * k }; }

// To the right in the picture, up in the picture, towards the viewer.
dai_vec3 seen_from(View view, const dai_vec3 &v) {
    if (view == ABOVE) return dai_vec3{ v.x, -v.z, v.y };
    const float turn = 6.2831853f / (float)SIDES * (float)view, s = std::sin(turn), c = std::cos(turn);
    return dai_vec3{ c * v.x - s * v.z, v.y, s * v.x + c * v.z };
}

uint32_t texel(float t) { return (uint32_t)((t - std::floor(t)) * (float)SKIN_PICTURE) % SKIN_PICTURE; }

uint32_t first_sample(float v) { return (uint32_t)std::max(0.0f, std::ceil(v - 0.5f)); }
uint32_t last_sample(float v) { return (uint32_t)std::min((float)SIDE_LENGTH, std::max(0.0f, std::floor(v + 0.5f))); }

}  // namespace

CardDrawing::CardDrawing(const Reach &reach) : reach_(reach), samples_((size_t)SIDE_LENGTH * SIDE_LENGTH * VIEWS) {}

void CardDrawing::draw(const std::vector<Piece> &pieces) {
    daipar::for_rows((int)VIEWS, [&](int view) {
        for (const Piece &piece : pieces) draw((View)view, piece);
    }, 1);
}

void CardDrawing::draw(View view, const Piece &piece) {
    for (size_t i = 0; i + 2 < piece.indices.size(); i += 3) {
        const Corner corners[3] = { piece.corners[piece.indices[i]], piece.corners[piece.indices[i + 1]],
                                    piece.corners[piece.indices[i + 2]] };
        fill(view, corners, piece.skin);
    }
}

CardDrawing::Spot CardDrawing::project(View view, const dai_vec3 &p) const {
    const float side = (float)SIDE_LENGTH, across = 0.5f * side / reach_.wide, middle = 0.5f * side;
    const dai_vec3 seen = seen_from(view, p);
    const float down = view == ABOVE ? middle - seen.y * across : (reach_.high - p.y) / reach_.height() * side;
    return { middle + seen.x * across, down, seen.z };
}

void CardDrawing::fill(View view, const Corner c[3], const Skin &skin) {
    const Spot a = project(view, c[0].position), b = project(view, c[1].position), d = project(view, c[2].position);
    const float area = (b.x - a.x) * (d.y - a.y) - (b.y - a.y) * (d.x - a.x);
    if (std::fabs(area) < 1e-6f) return;
    const uint32_t x0 = first_sample(std::min({ a.x, b.x, d.x })), x1 = last_sample(std::max({ a.x, b.x, d.x }));
    const uint32_t y0 = first_sample(std::min({ a.y, b.y, d.y })), y1 = last_sample(std::max({ a.y, b.y, d.y }));
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            Weights w;
            w.b = ((px - a.x) * (d.y - a.y) - (py - a.y) * (d.x - a.x)) / area;
            w.c = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / area;
            w.a = 1 - w.b - w.c;
            if (w.a < 0 || w.b < 0 || w.c < 0) continue;
            Sample &s = samples_[((size_t)view * SIDE_LENGTH + y) * SIDE_LENGTH + x];
            const float depth = w.a * a.depth + w.b * b.depth + w.c * d.depth;
            if (depth > s.depth) shade(view, c, w, skin, depth, &s);
        }
}

void CardDrawing::shade(View view, const Corner c[3], const Weights &w, const Skin &skin, float depth, Sample *out) {
    dai_vec3 color = skin.color;
    if (!skin.picture.empty()) {
        const float u = w.a * c[0].u + w.b * c[1].u + w.c * c[2].u, v = w.a * c[0].v + w.b * c[1].v + w.c * c[2].v;
        const uint8_t *p = &skin.picture[((size_t)texel(v) * SKIN_PICTURE + texel(u)) * 4];
        if (skin.cutout && p[3] < 128) return;
        color = dai_vec3{ color.x * to_linear(p[0]), color.y * to_linear(p[1]), color.z * to_linear(p[2]) };
    }
    dai_vec3 normal = sum(sum(times(c[0].normal, w.a), times(c[1].normal, w.b)), times(c[2].normal, w.c));
    normal = seen_from(view, normal);
    if (normal.z < 0) normal = times(normal, -1);       // the back of a leaf
    *out = { color, normal, depth };
}

CardDrawing::Sample CardDrawing::average(View view, uint32_t x, uint32_t y, uint32_t side, uint32_t *hits) const {
    Sample total;
    *hits = 0;
    for (uint32_t i = 0; i < side * side; ++i) {
        const Sample &s = samples_[((size_t)view * SIDE_LENGTH + y + i / side) * SIDE_LENGTH + x + i % side];
        if (s.depth <= NOTHING) continue;
        total.color = sum(total.color, s.color);
        total.normal = sum(total.normal, s.normal);
        ++*hits;
    }
    const float each = 1.0f / (float)std::max(*hits, 1u);
    total.color = times(total.color, each);
    total.normal = times(total.normal, each);
    return total;
}

float CardDrawing::stray() const {
    double sum = 0, weight = 0;
    for (View view = 0; view < SIDES; ++view)
        for (uint32_t y = 0; y < SIDE_LENGTH; y += SHOWN)
            for (uint32_t x = 0; x < SIDE_LENGTH; x += SHOWN) {
                uint32_t hits = 0;
                const dai_vec3 n = average(view, x, y, SHOWN, &hits).normal;
                sum += hits * std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
                weight += hits;
            }
    const float mean = weight > 0 ? (float)(sum / weight) : 1;
    // stray_normal() in shaders/include/fade.glsl leaves a mean length of 1 - k * k / 3,
    // from k = 1 on 2 / (3 * k)
    const float k = mean > 2.0f / 3 ? std::sqrt(3 * std::max(1 - mean, 0.0f)) : 2 / (3 * std::max(mean, 0.1f));
    return std::max(k, LEAST_STRAY);
}

bool CardDrawing::finish(std::vector<uint8_t> *color, std::vector<uint8_t> *normal) const {
    dai_vec3 mean{ 0, 0, 0 };
    size_t hit = 0;
    for (const Sample &s : samples_) {
        if (s.depth <= NOTHING) continue;
        mean = sum(mean, s.color);
        ++hit;
    }
    if (!hit) return false;
    mean = times(mean, 1.0f / (float)hit);
    const size_t row = (size_t)PICTURE * VIEWS * 4;
    color->resize(row * PICTURE);
    normal->resize(row * PICTURE);
    daipar::for_rows((int)PICTURE, [&](int line) {
        const uint32_t y = (uint32_t)line;
        uint8_t *shown = &(*color)[row * y], *facing = &(*normal)[row * y];
        for (uint32_t x = 0; x < PICTURE * VIEWS; ++x) {
            uint32_t hits = 0;
            Sample s = average(x / PICTURE, (x % PICTURE) * FINE, y * FINE, FINE, &hits);
            const float n = std::sqrt(s.normal.x * s.normal.x + s.normal.y * s.normal.y + s.normal.z * s.normal.z);
            s.normal = n > 0 ? times(s.normal, 1 / n) : dai_vec3{ 0, 0, 1 };
            // Around the model lies its mean colour: filtering at the edge finds no black.
            const dai_vec3 &c = hits ? s.color : mean;
            const uint8_t there = (uint8_t)(255 * hits / (FINE * FINE));
            for (uint8_t v : { to_srgb(c.x), to_srgb(c.y), to_srgb(c.z), there }) *shown++ = v;
            for (uint8_t v : { to_unorm(s.normal.x), to_unorm(s.normal.y), to_unorm(s.normal.z), (uint8_t)255 }) *facing++ = v;
        }
    });
    return true;
}

// Of the rows from `first` to before `end`: how wide they are, how much of that is
// covered, and the middle, all in samples.
CardDrawing::Band CardDrawing::band(View view, uint32_t first, uint32_t end) const {
    Band band;
    float from = 0;
    for (uint32_t y = first; y < end; ++y) {
        const Sample *samples = &samples_[((size_t)view * SIDE_LENGTH + y) * SIDE_LENGTH];
        const auto shown = [](const Sample &s) { return s.depth > NOTHING; };
        const Sample *left = std::find_if(samples, samples + SIDE_LENGTH, shown), *right = samples + SIDE_LENGTH;
        if (left == right) continue;
        while (!shown(right[-1])) --right;
        const float across = (float)(right - left);
        from += ((float)(left - samples) + 0.5f * across) * across;
        band.width += across;
        band.hits += (float)std::count_if(left, right, shown);
    }
    if (band.width > 0) band.middle = from / band.width;
    return band;
}

// The sun stands between the side and the top, and so does the share it sees: a crown
// is denser from above, where more of it lies behind each other.
void CardDrawing::slices(Slice out[SLICES]) const {
    const uint32_t rows = SIDE_LENGTH / SLICES;
    const float metres = 2 * reach_.wide / (float)SIDE_LENGTH;
    const float above = band(ABOVE, 0, SIDE_LENGTH).share();
    for (uint32_t i = 0; i < SLICES; ++i) {
        const uint32_t first = (SLICES - 1 - i) * rows;
        const Band front = band(0, first, first + rows), side = band(SIDES / 4, first, first + rows);
        const auto place = [&](const Band &b) { return b.width > 0 ? (b.middle - 0.5f * (float)SIDE_LENGTH) * metres : 0.0f; };
        const Band both{ 0, front.width + side.width, front.hits + side.hits };
        out[i] = { place(front), -place(side), 0.25f * both.width / (float)rows * metres, 0.5f * (both.share() + above) };
    }
}

}  // namespace dailand
