// Haze between mountains and mist in banks (include/dai_air.h).
// shaders/include/fog.glsl reads it.

#include "rhi_vulkan.hpp"

namespace {

const float HAZE_HEIGHT = 1200.0f, BANK_SIZE = 80.0f;
const float SUNWARD_BEGINS = 0.86f;         // cosine, about 30 degrees beside it
const float OF_THE_SKY = 2.0f;              // in place of that cosine: fog.glsl takes the painted sky's colours
const float BANK_CHANGE = 0.02f;            // banks also dissolve and form while they drift

} // namespace

void vk_air_uniforms(const dai_renderer *r, FrameUBO *u) {
    if (!r->air_on) return;
    const dai_air &a = r->air;
    float sunward[3] = { a.sunward.x, a.sunward.y, a.sunward.z };
    const bool one_color = v_dot(sunward, sunward) < 1e-12f;
    if (!one_color) v_norm(sunward);
    const dai_vec3 &ahead = one_color ? a.haze_color : a.sunward_color;
    const float haze[4] = { a.haze_color.x, a.haze_color.y, a.haze_color.z, fmaxf(a.haze, 0.0f) };
    const float bright[4] = { ahead.x, ahead.y, ahead.z, 1.0f / (a.haze_height > 0.0f ? a.haze_height : HAZE_HEIGHT) };
    const bool colorless = a.haze_color.x == 0 && a.haze_color.y == 0 && a.haze_color.z == 0;
    const bool of_sky = colorless && vk_painted_sky_active(r);
    const float from[4] = { sunward[0], sunward[1], sunward[2], of_sky ? OF_THE_SKY : SUNWARD_BEGINS };
    const float mist[4] = { a.fog_level, fminf(fmaxf(a.banks, 0.0f), 1.0f), 1.0f / (a.bank_size > 0.0f ? a.bank_size : BANK_SIZE), 0 };
    const float drift[4] = { -a.drift.x * a.time, -a.drift.y * a.time, a.time * BANK_CHANGE, 0 };
    std::memcpy(u->haze, haze, sizeof(haze));
    std::memcpy(u->haze_sunward, bright, sizeof(bright));
    std::memcpy(u->haze_from, from, sizeof(from));
    std::memcpy(u->mist, mist, sizeof(mist));
    std::memcpy(u->mist_drift, drift, sizeof(drift));
}

extern "C" void dai_render_air(dai_renderer *r, const dai_air *air) {
    if (!r) return;
    r->air_on = air != nullptr;
    if (air) r->air = *air;
}
