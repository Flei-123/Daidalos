#include "heightmap.hpp"

#include "dai_png.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace dailand {
namespace {

const float DEGREES = 57.2957795f;

bool ends_with(const std::string &text, const char *end) {
    const size_t n = std::strlen(end);
    return text.size() >= n && text.compare(text.size() - n, n, end) == 0;
}

struct Picture {
    uint32_t width = 0, height = 0;
};

// Calls put(index of the target, four source pixels, their shares) for every
// sample of a square laid over the whole picture.
template <class Put>
void lay_over(const Picture &from, uint32_t samples, Put put) {
    const float step_x = (float)(from.width - 1) / (float)(samples - 1);
    const float step_z = (float)(from.height - 1) / (float)(samples - 1);
    for (uint32_t z = 0; z < samples; ++z) {
        const float v = (float)z * step_z;
        const uint32_t z0 = std::min((uint32_t)v, from.height - 2);
        const float fz = v - (float)z0;
        for (uint32_t x = 0; x < samples; ++x) {
            const float u = (float)x * step_x;
            const uint32_t x0 = std::min((uint32_t)u, from.width - 2);
            const float fx = u - (float)x0;
            const size_t at = (size_t)z0 * from.width + x0;
            const size_t pixels[4] = { at, at + 1, at + from.width, at + from.width + 1 };
            const float shares[4] = { (1 - fx) * (1 - fz), fx * (1 - fz), (1 - fx) * fz, fx * fz };
            put((size_t)z * samples + x, pixels, shares);
        }
    }
}

bool too_small(const Picture &p, std::string *error) {
    if (p.width >= 2 && p.height >= 2) return false;
    *error = "needs at least 2 x 2 samples";
    return true;
}

bool read_picture(const uint8_t *file, size_t bytes, const HeightRange &range, Heights *out, std::string *error) {
    std::vector<uint16_t> grey;
    Picture from;
    char err[256] = { 0 };
    if (!daiimg::read_png_grey16(file, bytes, grey, &from.width, &from.height, err, sizeof(err))) {
        *error = err;
        return false;
    }
    if (too_small(from, error)) return false;
    out->samples = std::min(std::max(from.width, from.height), MAX_SAMPLES);
    out->values.resize((size_t)out->samples * out->samples);
    const float metres = (range.high - range.low) / 65535.0f;
    lay_over(from, out->samples, [&](size_t to, const size_t *pixel, const float *share) {
        float sum = 0;
        for (int i = 0; i < 4; ++i) sum += share[i] * grey[pixel[i]];
        out->values[to] = range.low + sum * metres;
    });
    return true;
}

bool read_floats(const uint8_t *file, size_t bytes, Heights *out, std::string *error) {
    const size_t count = bytes / sizeof(float);
    const size_t side = (size_t)std::lround(std::sqrt((double)count));
    if (side < 2 || side > MAX_SAMPLES || side * side * sizeof(float) != bytes) {
        *error = "a .r32 holds 2 to 4097 square rows of floats, this one has " + std::to_string(count) + " values";
        return false;
    }
    out->samples = (uint32_t)side;
    out->values.resize(count);
    std::memcpy(out->values.data(), file, bytes);
    for (float h : out->values)
        if (!std::isfinite(h)) { *error = "a height is not a number"; return false; }
    return true;
}

}  // namespace

bool read_heights(const std::string &name, const uint8_t *file, size_t bytes, const HeightRange &range, Heights *out,
                  std::string *error) {
    const bool read = ends_with(name, ".r32") ? read_floats(file, bytes, out, error)
                                              : read_picture(file, bytes, range, out, error);
    if (!read) return false;
    out->spacing = range.size > 0 ? range.size / (float)(out->samples - 1) : 1.0f;
    const auto ends = std::minmax_element(out->values.begin(), out->values.end());
    out->lowest = *ends.first;
    out->highest = *ends.second;
    return true;
}

bool read_weights(const uint8_t *file, size_t bytes, uint32_t samples, std::vector<uint8_t> *out, std::string *error) {
    std::vector<uint8_t> rgba;
    Picture from;
    char err[256] = { 0 };
    if (!daiimg::read_png(file, bytes, rgba, &from.width, &from.height, err, sizeof(err))) {
        *error = err;
        return false;
    }
    if (too_small(from, error)) return false;
    out->resize((size_t)samples * samples * 4);
    lay_over(from, samples, [&](size_t to, const size_t *pixel, const float *share) {
        for (int layer = 0; layer < 4; ++layer) {
            float sum = 0;
            for (int i = 0; i < 4; ++i) sum += share[i] * rgba[pixel[i] * 4 + layer];
            (*out)[to * 4 + layer] = (uint8_t)(sum + 0.5f);
        }
    });
    return true;
}

dai_vec3 Ground::origin() const {
    const float half = map->size() * 0.5f;
    return dai_vec3{ node.x - half, node.y, node.z - half };
}

namespace {

// The triangle under a point: its height there and how it climbs per sample.
struct Slab {
    float height, climb_x, climb_z;
};

bool slab_at(const Ground &ground, float x, float z, Slab *out) {
    if (!ground.map || ground.map->samples < 2) return false;
    const Heights &map = *ground.map;
    const dai_vec3 origin = ground.origin();
    const float last = (float)(map.samples - 1);
    const float u = (x - origin.x) / map.spacing, v = (z - origin.z) / map.spacing;
    if (!(u >= 0 && v >= 0 && u <= last && v <= last)) return false;
    const uint32_t column = std::min((uint32_t)u, map.samples - 2), row = std::min((uint32_t)v, map.samples - 2);
    const float fx = u - (float)column, fz = v - (float)row;
    const float *h = &map.values[(size_t)row * map.samples + column];
    const float h00 = h[0], h10 = h[1], h01 = h[map.samples], h11 = h[map.samples + 1];
    // dai_render_terrain and the collision shape split a cell from (1,0) to (0,1).
    if (fx + fz <= 1)
        *out = Slab{ h00 + (h10 - h00) * fx + (h01 - h00) * fz, h10 - h00, h01 - h00 };
    else
        *out = Slab{ h11 + (h01 - h11) * (1 - fx) + (h10 - h11) * (1 - fz), h11 - h01, h11 - h10 };
    out->height += ground.node.y;
    return true;
}

}  // namespace

bool Ground::height_at(float x, float z, float *y) const {
    Slab slab;
    if (!slab_at(*this, x, z, &slab)) return false;
    *y = slab.height;
    return true;
}

float Ground::steepness_at(float x, float z) const {
    Slab slab;
    if (!slab_at(*this, x, z, &slab)) return 0;
    return std::atan(std::hypot(slab.climb_x, slab.climb_z) / map->spacing) * DEGREES;
}

}  // namespace dailand
