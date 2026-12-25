// Snowy rock on the terrain: what the host asked for as the shader wants it
// (include/dai_alpine.h, shaders/include/alpine_ground.glsl).

#include "rhi_vulkan_terrain.hpp"

namespace {

const dai_vec3 LIMESTONE{ 0.342f, 0.332f, 0.332f }, SLATE{ 0.023f, 0.026f, 0.037f }, WHITE{ 0.84f, 0.89f, 0.96f };

void put(float *out, dai_vec3 color, dai_vec3 instead, float w) {
    const bool given = color.x > 0.0f || color.y > 0.0f || color.z > 0.0f;
    const dai_vec3 c = given ? color : instead;
    out[0] = c.x; out[1] = c.y; out[2] = c.z; out[3] = w;
}

} // namespace

bool vk_alpine_ground_active(const dai_renderer *r) {
    return r->alpine_on && r->terrain && r->quality >= DAI_QUALITY_HIGH;
}

AlpineValues vk_alpine_ground_values(const dai_renderer *r) {
    const dai_alpine_ground &g = r->alpine;
    const bool anywhere = g.snow_from == 0.0f && g.snow_full == 0.0f;
    const float from = anywhere ? 180.0f : g.snow_from, full = anywhere ? 520.0f : g.snow_full;
    AlpineValues v{};
    put(v.rock_light, g.rock_light, LIMESTONE, g.relief > 0.0f ? g.relief : 1.0f);
    put(v.rock_dark, g.rock_dark, SLATE, g.ledge > 0.0f ? g.ledge : 0.92f);
    put(v.snow, g.snow, WHITE, g.low_snow);
    v.snow_line[0] = from;
    v.snow_line[1] = full > from + 1.0f ? full : from + 1.0f;
    return v;
}

extern "C" void dai_render_alpine_ground(dai_renderer *r, const dai_alpine_ground *ground) {
    if (!r) return;
    r->alpine_on = ground != nullptr;
    if (ground) r->alpine = *ground;
}
