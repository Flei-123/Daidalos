// Rock, growth and snow on the terrain: what the host asked for as the shader wants it
// (include/dai_ground.h, shaders/include/broken_rock.glsl).

#include "rhi_vulkan_terrain.hpp"

namespace {

const dai_vec3 WHITE{ 0.84f, 0.89f, 0.96f };
const float LEVEL = 0.92f, SNOW_FROM = 180.0f, SNOW_FULL = 520.0f;
const float ANYWHERE = 1e6f;

} // namespace

bool vk_ground_detailed(const dai_renderer *r) { return r->terrain && r->quality >= DAI_QUALITY_HIGH; }

GroundValues vk_ground_values(const dai_renderer *r) {
    const dai_ground_look &g = r->ground_look;
    const bool usual = g.snow_from == 0.0f && g.snow_full == 0.0f;
    const float from = usual ? SNOW_FROM : g.snow_from, full = usual ? SNOW_FULL : g.snow_full;
    const bool colored = g.snow_color.x > 0.0f || g.snow_color.y > 0.0f || g.snow_color.z > 0.0f;
    const dai_vec3 white = colored ? g.snow_color : WHITE;
    return { { g.relief, g.stains, g.ledge > 0.0f ? g.ledge : LEVEL, 0.0f },
             { g.growth, g.growth_to != 0.0f ? g.growth_to : ANYWHERE, 0.0f, 0.0f },
             { white.x, white.y, white.z, g.snow },
             { from, full > from + 1.0f ? full : from + 1.0f, g.low_snow, 0.0f } };
}

extern "C" void dai_render_ground_look(dai_renderer *r, const dai_ground_look *look) {
    if (r) r->ground_look = look ? *look : dai_ground_look{};
}
