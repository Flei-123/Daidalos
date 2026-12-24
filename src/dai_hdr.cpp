#include "dai_hdr.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace daiimg {

namespace {

const double PI = 3.14159265358979323846;
const uint32_t MAX_EDGE = 32768;

bool fail(std::string *why, const char *what) {
    if (why) *why = what;
    return false;
}

struct Reader {
    const uint8_t *at, *end;
    bool line(std::string *out) {
        const uint8_t *stop = (const uint8_t *)std::memchr(at, '\n', (size_t)(end - at));
        if (!stop) return false;
        out->assign((const char *)at, (size_t)(stop - at));
        at = stop + 1;
        return true;
    }
};

/* Header lines up to an empty one, then the size. */
bool read_header(Reader &r, HdrPicture *out, std::string *why) {
    std::string text;
    if (!r.line(&text) || text.compare(0, 2, "#?") != 0) return fail(why, "not a Radiance .hdr");
    bool rgbe = false;
    while (r.line(&text) && !text.empty()) rgbe = rgbe || text == "FORMAT=32-bit_rle_rgbe";
    if (!rgbe) return fail(why, "only 32-bit_rle_rgbe is read");
    unsigned h = 0, w = 0;
    if (!r.line(&text) || std::sscanf(text.c_str(), "-Y %u +X %u", &h, &w) != 2)
        return fail(why, "only pictures from top left to bottom right are read");
    if (!w || !h || w > MAX_EDGE || h > MAX_EDGE) return fail(why, "impossible size");
    out->w = w;
    out->h = h;
    return true;
}

/* One channel of a row: a count above 128 repeats a byte, others copy. */
bool read_channel(Reader &r, uint8_t *row, uint32_t w) {
    for (uint32_t x = 0; x < w;) {
        if (r.end - r.at < 2) return false;
        const uint32_t code = *r.at++;
        const bool repeated = code > 128;
        const uint32_t count = repeated ? code - 128 : code;
        if (!count || x + count > w || (size_t)(r.end - r.at) < (repeated ? 1 : count)) return false;
        for (uint32_t i = 0; i < count; ++i) row[(x + i) * 4] = repeated ? *r.at : r.at[i];
        r.at += repeated ? 1 : count;
        x += count;
    }
    return true;
}

bool read_row(Reader &r, std::vector<uint8_t> &rgbe, uint32_t w) {
    if (r.end - r.at < 4) return false;
    const bool packed = r.at[0] == 2 && r.at[1] == 2 && ((uint32_t)r.at[2] << 8 | r.at[3]) == w;
    if (!packed) {                                           /* plain pixels, four bytes each */
        if ((size_t)(r.end - r.at) < rgbe.size()) return false;
        std::memcpy(rgbe.data(), r.at, rgbe.size());
        r.at += rgbe.size();
        return true;
    }
    r.at += 4;
    for (int c = 0; c < 4; ++c)
        if (!read_channel(r, rgbe.data() + c, w)) return false;
    return true;
}

double luminance(const float *px) { return 0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]; }

struct Sum {
    double rgb[3] = { 0, 0, 0 }, weight = 0;
    void add(const float *px, double w) {
        for (int c = 0; c < 3; ++c) rgb[c] += px[c] * w;
        weight += w;
    }
    dai_vec3 times(double f) const { return dai_vec3{ (float)(rgb[0] * f), (float)(rgb[1] * f), (float)(rgb[2] * f) }; }
    dai_vec3 mean() const { return weight > 0 ? times(1.0 / weight) : dai_vec3{}; }
};

/* Calls visit(pixel, direction, solid angle) for the whole sphere. */
template <class Visit> void each_pixel(const HdrPicture &sky, Visit visit) {
    for (uint32_t y = 0; y < sky.h; ++y) {
        const float v = ((float)y + 0.5f) / (float)sky.h;
        const double angle = 2 * PI / sky.w * PI / sky.h * std::sin(PI * v);
        for (uint32_t x = 0; x < sky.w; ++x)
            visit(&sky.rgb[((size_t)y * sky.w + x) * 3], sky_direction(((float)x + 0.5f) / (float)sky.w, v), angle);
    }
}

double dot(const dai_vec3 &a, const dai_vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

/* The middle of what is at least half as bright as the brightest pixel nearby;
 * a sun often burns out over several pixels. */
dai_vec3 find_sun(const HdrPicture &sky, double cos_reach) {
    double brightest = 0;
    dai_vec3 peak{ 0, 1, 0 };
    each_pixel(sky, [&](const float *px, const dai_vec3 &d, double) {
        if (d.y > 0 && luminance(px) > brightest) { brightest = luminance(px); peak = d; }
    });
    double x = 0, y = 0, z = 0;
    each_pixel(sky, [&](const float *px, const dai_vec3 &d, double angle) {
        if (dot(d, peak) < cos_reach || luminance(px) < 0.5 * brightest) return;
        x += d.x * angle; y += d.y * angle; z += d.z * angle;
    });
    const double length = std::sqrt(x * x + y * y + z * z);
    if (length <= 0) return peak;
    return dai_vec3{ (float)(x / length), (float)(y / length), (float)(z / length) };
}

} // namespace

bool read_hdr(const uint8_t *file, size_t size, HdrPicture *out, std::string *why) {
    Reader r{ file, file + size };
    if (!read_header(r, out, why)) return false;
    /* a packed row takes at least two bytes per 127 pixels and channel */
    if (size / 8 < (size_t)out->h * (out->w / 127)) return fail(why, "cut off");
    out->rgb.resize((size_t)out->w * out->h * 3);
    std::vector<uint8_t> rgbe((size_t)out->w * 4);
    float *px = out->rgb.data();
    for (uint32_t y = 0; y < out->h; ++y) {
        if (!read_row(r, rgbe, out->w)) return fail(why, "damaged or cut off");
        for (uint32_t x = 0; x < out->w; ++x) {
            const uint8_t *in = &rgbe[(size_t)x * 4];
            const float scale = in[3] ? std::ldexp(1.0f, (int)in[3] - (128 + 8)) : 0.0f;
            for (int c = 0; c < 3; ++c) *px++ = (float)in[c] * scale;
        }
    }
    return true;
}

dai_vec3 sky_direction(float u, float v) {
    const double around = (u - 0.5) * 2 * PI, up = (0.5 - v) * PI;
    return dai_vec3{ (float)(std::sin(around) * std::cos(up)), (float)std::sin(up), (float)(-std::cos(around) * std::cos(up)) };
}

SkyLight measure_sky(const HdrPicture &sky) {
    /* wide enough for the glare around a sun, narrow against a window or a cloud */
    const double cos_sun = std::cos(4.0 * PI / 180);
    /* a "sun" weaker than this share of the sky's own light casts no shadow worth drawing */
    const double min_share = 0.25;
    SkyLight light;
    light.sun_direction = find_sun(sky, cos_sun);
    Sum sun, above, below;
    each_pixel(sky, [&](const float *px, const dai_vec3 &d, double angle) {
        if (dot(d, light.sun_direction) > cos_sun) sun.add(px, angle);
        else (d.y > 0 ? above : below).add(px, angle);
    });
    light.sky_color = above.mean();
    light.ground_color = below.mean();
    light.sun_color = sun.times(1.0);
    const float sun_light[3] = { light.sun_color.x, light.sun_color.y, light.sun_color.z };
    const float sky_light[3] = { light.sky_color.x, light.sky_color.y, light.sky_color.z };
    light.has_sun = luminance(sun_light) > min_share * PI * luminance(sky_light);
    return light;
}

} // namespace daiimg
