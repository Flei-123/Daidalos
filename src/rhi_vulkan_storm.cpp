// What a storm adds to a frame (dai_storm.h): numbers for rain.vert, painted_sky.glsl
// and wet.glsl.

#include "rhi_vulkan.hpp"

#include <algorithm>

namespace {

const dai_vec2 kLightAir = { 0.6f, 0.25f };     // without a wind rain is not quite upright either
const float kRainBox = 16.0f;                   // BOX in shaders/rain.vert

} // namespace

void vk_storm_uniforms(const dai_renderer *r, FrameUBO *u) {
    const StormLook &s = r->storm;
    const bool wind = s.wind.x != 0 || s.wind.y != 0;
    const dai_vec2 speed = wind ? s.wind : kLightAir;
    const dai_vec2 moved = wind ? s.wind_moved
                                : dai_vec2{ kLightAir.x * r->rain_seconds, kLightAir.y * r->rain_seconds };
    const float rain[4] = { speed.x, speed.y, fmodf(moved.x, kRainBox), fmodf(moved.y, kRainBox) };
    std::memcpy(u->rain_wind, rain, sizeof(rain));

    float toward[3] = { s.lightning.toward.x, s.lightning.toward.y, s.lightning.toward.z };
    if (v_dot(toward, toward) < 1e-12f) toward[1] = 1;
    v_norm(toward);
    const float lightning[4] = { toward[0], toward[1], toward[2], std::max(s.lightning.glow, 0.0f) };
    const float bolt[4] = { std::max(s.lightning.bolt, 0.0f), s.lightning.shape, 0, 0 };
    std::memcpy(u->lightning, lightning, sizeof(lightning));
    std::memcpy(u->lightning_bolt, bolt, sizeof(bolt));

    for (uint32_t i = 0; i < s.spot_count; ++i) {
        const dai_wet_spot &w = s.spots[i];
        const float spot[4] = { w.at.x, w.at.y, w.at.z, std::max(w.radius, 1e-3f) };
        std::memcpy(u->wet_spot[i], spot, sizeof(spot));
        u->wet_much[i / 4][i % 4] = w.wetness;
    }
}

extern "C" void dai_render_rain_wind(dai_renderer *r, dai_vec2 speed, dai_vec2 moved) {
    if (!r) return;
    r->storm.wind = speed;
    r->storm.wind_moved = moved;
}

extern "C" void dai_render_lightning(dai_renderer *r, const dai_lightning *lightning) {
    if (r) r->storm.lightning = lightning ? *lightning : dai_lightning{};
}

extern "C" void dai_render_wet_spots(dai_renderer *r, const dai_wet_spot *spots, uint32_t count) {
    if (!r) return;
    r->storm.spot_count = spots ? std::min<uint32_t>(count, DAI_WET_SPOTS) : 0;
    std::copy(spots, spots + r->storm.spot_count, r->storm.spots);
}
