// What lights the running scene: its surroundings, the sun and the lamps.
#include "game_state.hpp"

#include "dai_sky.h"
#include "dai_weather.h"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

const uint32_t RESCAN_FRAMES = 30;

int light_transform(void *, dai_node node, dai_vec3 *pos, dai_quat *rot) {
    return live_transform(node, pos, rot);
}

dai_host_sun default_sun() {
    dai_host_sun sun;
    sun.to_sun = dai_vec3{ 0.42f, 0.80f, 0.42f };
    sun.color = dai_vec3{ 1.0f, 0.95f, 0.86f };
    sun.intensity = 1.3f;
    return sun;
}

// Which nodes say something about light, or show a picture, changes rarely and finding out means
// reading every node, so that is refreshed only now and then; the lights
// themselves are read every frame.
void rescan(LightCache *cache) {
    cache->nodes.clear();
    cache->glows.clear();
    cache->strings.clear();
    cache->dirt.clear();
    cache->slime.clear();
    cache->decals.clear();
    cache->screens.clear();
    cache->surroundings = DAI_INVALID_NODE;
    for (dai_node n : all_nodes(state().doc)) {
        const dai_node_desc *record = dai_doc_peek(state().doc, n);
        if (!record) continue;
        const dai_node_desc &r = *record;
        if (r.light) cache->nodes.push_back(n);
        if (r.glow) cache->glows.push_back(n);
        if (r.lights) cache->strings.push_back(n);
        if (r.dirt) cache->dirt.push_back(n);
        if (r.slime) cache->slime.push_back(n);
        if (r.decal) cache->decals.push_back(n);
        if (r.screen) cache->screens.push_back(n);
        if (r.environment[0] && cache->surroundings == DAI_INVALID_NODE) cache->surroundings = n;
    }
}

SceneLight read_light(const LightCache &cache, const double *moment) {
    SceneLight out;
    dai_node_desc r{};
    const bool described = cache.surroundings != DAI_INVALID_NODE &&
                           dai_doc_get(state().doc, cache.surroundings, &r) == DAI_OK && r.environment[0];
    if (described) dai_environment_parse(r.environment, &out.environment, nullptr, 0);
    else out.sun = default_sun();
    dai_lights_host_read(state().doc, light_transform, nullptr, &cache.nodes, &out.lamps, &out.sun, moment, &out.owners);
    if (const dailight::PhotoSky *sky = photo_sky(out.environment)) light_from_sky(*sky, &out);
    return out;
}

}  // namespace

std::string light_group_of(dai_node node) { return dai_light_group_of(state().doc, node); }

SceneLight scene_light() {
    LightCache fresh;
    rescan(&fresh);
    return read_light(fresh, nullptr);
}

void apply_lights(float alpha, const dai_vec3 &eye) {
    State &g = state();
    if (!g.renderer || !g.doc) return;
    // A lamp that is off is not on the list; switched on, it must shine in this very picture.
    const uint64_t lamps = dai_doc_lamp_revision(g.doc);
    if ((g.lights.frame++ % RESCAN_FRAMES) == 0 || lamps != g.lights.lamps) rescan(&g.lights);
    g.lights.lamps = lamps;
    SceneLight &light = g.lights.shown;
    const double moment = land_seconds(since_tick(alpha));
    light = read_light(g.lights, &moment);
    power_lamps(&light.lamps, &light.owners);
    apply_glows(g.lights.glows, &light.lamps);
    apply_light_strings(g.lights.strings, moment, &light.lamps);
    apply_dirt(g.lights.dirt);
    power_surfaces();
    dim_lamp_groups(light.lamps, light.owners);
    light_storm(since_tick(alpha), &light);
    apply_slime(g.lights.slime, moment, eye);
    const dai_environment &env = light.environment;
    dai_render_sun(g.renderer, light.sun.to_sun, light.sun.color, light.sun.intensity);
    dai_render_lights(g.renderer, light.lamps.data(), (uint32_t)light.lamps.size());
    dai_render_ambient(g.renderer, env.sky, env.ground, env.ambient);
    dai_render_sky_look(g.renderer, env.sky_brightness, env.sky_turn, light.brightest_sky);
    // The renderer reads 0 as "keep the last one"; a scene or film that says 0 means black.
    dai_render_exposure(g.renderer, std::max(env.exposure * eyes_gain(), 1e-4f));
    dai_render_shadow_extent(g.renderer, env.shadow_extent);
    dai_render_fog(g.renderer, env.fog, env.fog_color);
    dai_render_ground_fog(g.renderer, env.ground_fog, env.ground_fog_height);
    const dai_weather weather{ env.wet, env.rain, (float)moment };
    dai_render_weather(g.renderer, &weather);
}

}  // namespace daigame
