#include "photo_sky.hpp"
#include "baked_light.hpp"

#include <algorithm>
#include <cmath>

namespace dailight {
namespace {

const double PI = 3.14159265358979323846;
const uint32_t DOME_WIDTH = 128, DOME_HEIGHT = 64;
/* How far bright clouds stand out from the mean of a sky; past it is the sun. */
const float CLOUDS = 8.0f;

float luminance(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

void add_capped(const float px[3], float brightest, double sum[3]) {
    const float l = luminance(px);
    const float k = brightest > 0 && l > brightest ? brightest / l : 1.0f;
    for (int c = 0; c < 3; ++c) sum[c] += px[c] * k;
}

SkyDome shrink(const daiimg::HdrPicture &picture, float brightest) {
    SkyDome dome;
    dome.w = std::min(DOME_WIDTH, picture.w);
    dome.h = std::min(DOME_HEIGHT, picture.h);
    dome.rgb.reserve((size_t)dome.w * dome.h * 3);
    for (uint32_t y = 0; y < dome.h; ++y)
        for (uint32_t x = 0; x < dome.w; ++x) {
            const uint32_t x0 = x * picture.w / dome.w, x1 = (x + 1) * picture.w / dome.w;
            const uint32_t y0 = y * picture.h / dome.h, y1 = (y + 1) * picture.h / dome.h;
            double sum[3] = {};
            for (uint32_t py = y0; py < y1; ++py)
                for (uint32_t px = x0; px < x1; ++px)
                    add_capped(&picture.rgb[((size_t)py * picture.w + px) * 3], brightest, sum);
            for (double s : sum) dome.rgb.push_back((float)(s / ((double)(x1 - x0) * (y1 - y0))));
        }
    return dome;
}

} // namespace

void SkyDome::radiance(const dai_vec3 &dir, float out[3]) const {
    const double across = std::atan2((double)dir.x, -(double)dir.z) / (2 * PI) + 0.5 + turn / 360.0;
    const double down = 0.5 - std::asin(std::clamp((double)dir.y, -1.0, 1.0)) / PI;
    const double x = (across - std::floor(across)) * w - 0.5, y = std::clamp(down * h - 0.5, 0.0, h - 1.0);
    const uint32_t y0 = (uint32_t)y, y1 = std::min(y0 + 1, h - 1);
    const uint32_t x0 = (uint32_t)(std::floor(x) + w) % w, x1 = (x0 + 1) % w;
    const float fx = (float)(x - std::floor(x)), fy = (float)(y - y0);
    const auto at = [&](uint32_t tx, uint32_t ty, int c) { return rgb[((size_t)ty * w + tx) * 3 + c]; };
    for (int c = 0; c < 3; ++c)
        out[c] = brightness * ((at(x0, y0, c) * (1 - fx) + at(x1, y0, c) * fx) * (1 - fy) +
                               (at(x0, y1, c) * (1 - fx) + at(x1, y1, c) * fx) * fy);
}

bool read_photo_sky(const uint8_t *file, size_t size, PhotoSky *out, std::string *error) {
    daiimg::HdrPicture picture;
    if (!daiimg::read_hdr(file, size, &picture, error)) return false;
    *out = PhotoSky();
    out->w = picture.w;
    out->h = picture.h;
    out->light = daiimg::measure_sky(picture);
    const float mean[3] = { out->light.sky_color.x, out->light.sky_color.y, out->light.sky_color.z };
    if (out->light.has_sun) out->brightest = CLOUDS * luminance(mean);
    out->texels.reserve((size_t)picture.w * picture.h);
    for (size_t i = 0; i < picture.rgb.size(); i += 3) out->texels.push_back(pack_rgb9e5(&picture.rgb[i]));
    out->dome = shrink(picture, out->brightest);
    return true;
}

dai_vec3 turned_sky(const dai_vec3 &v, float degrees) {
    const double a = degrees * PI / 180, s = std::sin(a), c = std::cos(a);
    return dai_vec3{ (float)(v.x * c + v.z * s), v.y, (float)(v.z * c - v.x * s) };
}

} // namespace dailight
