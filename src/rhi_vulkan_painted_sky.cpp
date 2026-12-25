// A sky of gradients, clouds and stars (dai_render_painted_sky, include/dai_sky.h).
// shaders/include/painted_sky.glsl draws it.

#include "rhi_vulkan.hpp"

#include <algorithm>

namespace {

const float GLOW_BEGINS = 37.0f, GLOW_FULL = 4.0f;     // degrees
const float CLOUD_HIGH_UP = 0.31f, STARS_REACH = 0.1f;

float cosine(float degrees) { return std::cos(degrees * 3.14159265f / 180.0f); }

// The shader reads every place of the list: the last stop fills what is left.
void set_stops(const dai_sky_stop *stops, uint32_t count, float out[DAI_SKY_STOPS][4]) {
    for (uint32_t i = 0; i < DAI_SKY_STOPS; ++i) {
        const dai_sky_stop &s = stops[std::min(i, count - 1)];
        const float values[4] = { s.color.x, s.color.y, s.color.z, s.up };
        std::memcpy(out[i], values, sizeof(values));
    }
}

void set_clouds(const dai_painted_sky &s, FrameUBO *u) {
    const float high_up = s.cloud_high_up > s.cloud_low_up ? s.cloud_high_up : s.cloud_low_up + CLOUD_HIGH_UP;
    const float low[4] = { s.cloud_low.x, s.cloud_low.y, s.cloud_low.z, s.cloud_low_up };
    const float high[4] = { s.cloud_high.x, s.cloud_high.y, s.cloud_high.z, high_up };
    // the layer moves with the wind, so what is looked up moves against it; its y runs along -z
    const float shape[4] = { std::min(std::max(s.clouds, 0.0f), 1.0f), -s.cloud_drift.x * s.time, s.cloud_drift.y * s.time,
                             s.cloud_change * s.time };
    std::memcpy(u->cloud_low, low, sizeof(low));
    std::memcpy(u->cloud_high, high, sizeof(high));
    std::memcpy(u->cloud_shape, shape, sizeof(shape));
}

} // namespace

bool vk_painted_sky_active(const dai_renderer *r) {
    return r->painted_sky_on && r->sky_enabled && !vk_sky_photographed(r);
}

void vk_painted_sky_uniforms(const dai_renderer *r, FrameUBO *u) {
    if (!vk_painted_sky_active(r)) return;
    const dai_painted_sky &s = r->painted_sky;
    set_stops(s.sunward_stops, s.sunward_count, u->sky_sunward);
    if (s.away_count) set_stops(s.away_stops, s.away_count, u->sky_away);
    else              set_stops(s.sunward_stops, s.sunward_count, u->sky_away);
    float level[3] = { s.sunward.x, 0, s.sunward.z };
    if (v_dot(level, level) < 1e-12f) level[2] = -1;
    v_norm(level);
    const float glow[4] = { level[0], cosine(s.glow_begins > 0 ? s.glow_begins : GLOW_BEGINS), level[2],
                            cosine(s.glow_full > 0 ? s.glow_full : GLOW_FULL) };
    const float stars[4] = { std::max(s.stars, 0.0f), s.stars_up, 1.0f / STARS_REACH,
                             std::min(std::max(s.heaps, 0.0f), 1.0f) };
    std::memcpy(u->sky_glow, glow, sizeof(glow));
    std::memcpy(u->sky_stars, stars, sizeof(stars));
    set_clouds(s, u);
}

extern "C" void dai_render_painted_sky(dai_renderer *r, const dai_painted_sky *sky) {
    if (!r) return;
    r->painted_sky_on = sky && sky->sunward_count;
    if (!r->painted_sky_on) return;
    r->painted_sky = *sky;
    r->painted_sky.sunward_count = std::min<uint32_t>(sky->sunward_count, DAI_SKY_STOPS);
    r->painted_sky.away_count = std::min<uint32_t>(sky->away_count, DAI_SKY_STOPS);
}
