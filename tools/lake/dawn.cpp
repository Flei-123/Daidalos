// Winter dawn over the lake: the sky, the air and the water at one moment.

#include "lake_parts.hpp"

#include "dai_air.h"
#include "dai_sky.h"

#include <cmath>

namespace lake {
namespace {

struct Stop { float up; float r, g, b, gain; };      // sRGB 0..255

// The summit stands at 0.20 and the wide picture ends near 0.33.
const Stop SUNRISE[] = { { 0.000f, 255, 100, 56, 1.90f }, { 0.165f, 255, 120, 74, 1.90f }, { 0.196f, 255, 142, 98, 1.60f },
                         { 0.216f, 255, 168, 128, 0.82f }, { 0.234f, 238, 146, 152, 0.60f }, { 0.254f, 178, 122, 174, 0.42f },
                         { 0.280f, 104, 108, 184, 0.31f }, { 0.325f, 42, 82, 164, 0.24f }, { 0.460f, 15, 42, 106, 0.19f },
                         { 1.000f, 7, 20, 60, 0.17f } };
const Stop AWAY[] = { { 0.00f, 120, 104, 150, 0.30f }, { 0.17f, 112, 106, 164, 0.28f }, { 0.22f, 86, 98, 168, 0.25f },
                      { 0.30f, 40, 74, 150, 0.22f }, { 0.46f, 15, 42, 104, 0.19f }, { 1.00f, 7, 20, 60, 0.17f } };
const Stop CLOUD_LOW{ 0.19f, 255, 126, 80, 1.50f }, CLOUD_HIGH{ 0.31f, 188, 128, 172, 0.34f };
const dai_vec3 HAZE{ 0.018f, 0.040f, 0.130f }, WARM_HAZE{ 0.130f, 0.095f, 0.215f }, MIST{ 0.008f, 0.026f, 0.060f };
const dai_vec3 SUNWARD{ 0, 0, -1 };

float linear(float srgb) {
    const float c = srgb / 255;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}
dai_vec3 color(const Stop &s) { return { linear(s.r) * s.gain, linear(s.g) * s.gain, linear(s.b) * s.gain }; }

template <size_t N> uint32_t set_stops(const Stop (&from)[N], dai_sky_stop *to) {
    static_assert(N <= DAI_SKY_STOPS, "more stops than a sky has");
    for (size_t i = 0; i < N; ++i) to[i] = { from[i].up, color(from[i]) };
    return (uint32_t)N;
}

void set_sky(dai_renderer *r, float seconds) {
    dai_painted_sky s = {};
    s.sunward_count = set_stops(SUNRISE, s.sunward_stops);
    s.away_count = set_stops(AWAY, s.away_stops);
    s.sunward = SUNWARD;
    s.clouds = 0.85f;
    s.cloud_low = color(CLOUD_LOW);   s.cloud_low_up = CLOUD_LOW.up;
    s.cloud_high = color(CLOUD_HIGH); s.cloud_high_up = CLOUD_HIGH.up;
    s.cloud_drift = { 0.012f, 0.004f };
    s.cloud_change = 0.004f;
    s.stars = 1.6f;
    s.stars_up = 0.23f;
    s.time = seconds;
    dai_render_painted_sky(r, &s);
}

void set_air(dai_renderer *r, float seconds) {
    dai_render_fog(r, 0, MIST);
    dai_render_ground_fog(r, 0.0032f, 6.0f);
    dai_air a = {};
    a.haze = 1.0f / 10000;
    a.haze_color = HAZE;
    a.sunward_color = WARM_HAZE;
    a.sunward = SUNWARD;
    a.fog_level = WATER_LEVEL;
    a.banks = 1.0f;
    a.bank_size = 77;
    a.drift = { 1.6f, -0.4f };
    a.time = seconds;
    dai_render_air(r, &a);
}

void set_water(dai_renderer *r, float seconds) {
    dai_water_desc w = {};
    w.level = WATER_LEVEL;
    w.min_x = -1200; w.max_x = 1200; w.min_z = -1650; w.max_z = 180;
    w.shallow_color = { 0.004f, 0.012f, 0.018f };
    w.deep_color = { 0.0012f, 0.0044f, 0.0070f };
    w.ripple_strength = 0.30f;
    w.gusts = 1;
    w.flow = { 0.05f, 0.42f };
    w.time = seconds;
    dai_render_water(r, &w);
}

} // namespace

void set_dawn(dai_renderer *r, float seconds) {
    set_sky(r, seconds);
    set_air(r, seconds);
    set_water(r, seconds);
}

} // namespace lake
