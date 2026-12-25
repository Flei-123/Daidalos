// Landscapes at dawn: painted sky, air, waves and snowy rock.
//
//   DAI_SHADER_DIR=shaders ./build/test_landscape
//
//   [1] a moment of the film looks the same whether it was played to or jumped to
//   [2] distance haze hides far things more than near ones and turns warm towards the sun
//   [3] a lamp lights the mist that lies around it
//   [4] waves are not a tile: the lake looks different one repeat further
//   [5] snow lies on ledges and high up; low quality keeps the layers and its speed
//   [6] a reflection probe sees mountains, not the sky in front of which they stand
//   [7] the lens can be shifted without turning the view

#include "dai_air.h"
#include "dai_ground.h"
#include "dai_reflection_probes.h"
#include "dai_sky.h"
#include "stage.hpp"

using namespace stage;

namespace {

double difference(const Picture &a, const Picture &b) {
    double sum = 0;
    for (size_t i = 0; i < a.px.size(); ++i) sum += std::fabs(a.px[i] - b.px[i]);
    return sum / (double)a.px.size();
}

Rgb mean(const Picture &p, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1) {
    Rgb m;
    const double n = (double)(x1 - x0) * (y1 - y0);
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x) {
            const Rgb c = p.at(x, y);
            m.r += c.r / n; m.g += c.g / n; m.b += c.b / n;
        }
    return m;
}

dai_painted_sky dawn(float time) {
    dai_painted_sky s = {};
    s.sunward = { 0, 0, -1 };
    s.sunward_count = s.away_count = 2;
    s.sunward_stops[0] = { 0, { 1.0f, 0.3f, 0.1f } };   s.sunward_stops[1] = { 1, { 0.02f, 0.05f, 0.2f } };
    s.away_stops[0] = { 0, { 0.1f, 0.1f, 0.2f } };      s.away_stops[1] = { 1, { 0.02f, 0.05f, 0.2f } };
    s.clouds = 0.8f;
    s.cloud_low = { 1, 0.4f, 0.2f };        s.cloud_low_up = 0.1f;
    s.cloud_high = { 0.4f, 0.2f, 0.4f };    s.cloud_high_up = 0.5f;
    s.cloud_drift = { 0.05f, 0.02f };
    s.cloud_change = 0.02f;
    s.time = time;
    return s;
}

dai_air valley_air(float time) {
    dai_air a = {};
    a.haze = 1.0f / 200;
    a.haze_color = { 0.05f, 0.1f, 0.4f };
    a.sunward_color = { 0.4f, 0.1f, 0.05f };
    a.sunward = { 0, 0, -1 };
    a.banks = 1;
    a.bank_size = 10;
    a.drift = { 1, 0.5f };
    a.time = time;
    return a;
}

dai_water_desc lake(float time) {
    dai_water_desc w = {};
    w.min_x = w.min_z = -200; w.max_x = w.max_z = 200;
    w.deep_color = { 0.01f, 0.02f, 0.03f };
    w.ripple_strength = 0.3f;
    w.gusts = 1;
    w.flow = { 0.1f, 0.4f };
    w.time = time;
    return w;
}

void set_moment(Stage &s, float time) {
    const dai_painted_sky sky = dawn(time);
    const dai_air air = valley_air(time);
    const dai_water_desc water = lake(time);
    dai_render_painted_sky(s.r, &sky);
    dai_render_air(s.r, &air);
    dai_render_water(s.r, &water);
    dai_render_ground_fog(s.r, 0.02f, 3);
}

void clear(Stage &s) {
    s.things.clear();
    s.lamps.clear();
    dai_render_sky(s.r, 0);
    dai_render_painted_sky(s.r, nullptr);
    dai_render_air(s.r, nullptr);
    dai_render_water(s.r, nullptr);
    dai_render_ground_fog(s.r, 0, 3);
    s.effects("");
}

void check_time(Stage &s) {
    dai_render_sky(s.r, 1);
    s.effects("antialias=taa light_shafts=on");
    s.look({ 0, 3, 10 }, { 0, 3, 0 }, 60);
    set_moment(s, 7);
    const Picture jumped = s.still();
    for (float t : { 1.0f, 3.0f, 5.0f }) { set_moment(s, t); s.still(); }
    const Picture earlier = s.still();
    set_moment(s, 7);
    const Picture played = s.still();
    CHECK(difference(jumped, played) == 0, "played and jumped differ by %f", difference(jumped, played));
    CHECK(difference(jumped, earlier) > 0.5, "nothing moves: %f", difference(jumped, earlier));
    clear(s);
}

// Fair weather clouds stand over a clear sky, bright in the sun and dark below, and drift.
void check_heaps(Stage &s) {
    dai_render_sky(s.r, 1);
    s.effects("");
    s.look({ 0, 0, 0 }, { 0, 0.6f, -1 }, 60);
    dai_painted_sky fair = {};
    fair.sunward_count = 1;
    fair.sunward_stops[0] = { 0, { 0.05f, 0.1f, 0.4f } };
    fair.cloud_low = { 0.3f, 0.3f, 0.3f };
    fair.cloud_high = { 1, 1, 1 };
    fair.cloud_drift = { 0.1f, 0 };
    auto sky_with = [&](float heaps, float time) {
        fair.heaps = heaps;
        fair.time = time;
        dai_render_painted_sky(s.r, &fair);
        return s.still();
    };
    const Picture clear_sky = sky_with(0, 0), some = sky_with(0.4f, 0), many = sky_with(1, 0);
    const double few = difference(clear_sky, some), lots = difference(clear_sky, many);
    CHECK(few > 1 && lots > 1.3 * few, "cover %f and %f", few, lots);
    CHECK(difference(some, sky_with(0.4f, 0)) == 0, "the same moment differs");
    CHECK(difference(some, sky_with(0.4f, 5)) > 0.5, "they stand still");
    clear(s);
}

void check_haze(Stage &s) {
    dai_air a = valley_air(0);
    a.banks = 0;
    dai_render_air(s.r, &a);
    auto black_wall = [&](float z, float far_side) {
        s.things.clear();
        s.add(DAI_MESH_BOX, { 0, 0, z }, { 200, 200, 1 }, { 0, 0, 0 });
        dai_render_camera(s.r, { 0, 0, 0 }, { 0, 0, far_side }, { 0, 1, 0 }, 20, 0.1f, 1000);
        return s.draw(1).middle();
    };
    const Rgb close = black_wall(-10, -1), far = black_wall(-300, -1), away = black_wall(300, 1);
    CHECK(far.sum() > 4 * close.sum(), "near %f, far %f", close.sum(), far.sum());
    CHECK(far.r > 1.5 * far.b, "towards the sun %f %f", far.r, far.b);
    CHECK(away.b > 1.5 * away.r, "away from it %f %f", away.r, away.b);
    clear(s);
}

void check_lit_mist(Stage &s) {
    s.effects("light_shafts=on");
    dai_render_ground_fog(s.r, 0.03f, 5);
    s.look({ 0, 1, 10 }, { 0, 1, 0 });
    s.add(DAI_MESH_BOX, { 0, 0, -10 }, { 50, 50, 1 }, { 0, 0, 0 });
    const Picture dark = s.draw();
    s.lamps.push_back(dai_light_area({ 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 }, 2, 2, { 0, 1, 1 }, 6, 40));
    s.lamps.back().unmirrored = 1;
    const Picture lit = s.draw();
    CHECK(lit.middle().g > dark.middle().g + 10, "mist around the lamp %f, without %f", lit.middle().g, dark.middle().g);
    CHECK(lit.middle().g > lit.at(4, HEIGHT / 2).g, "no brighter near the lamp");
    clear(s);
}

void check_waves(Stage &s) {
    dai_render_sky(s.r, 1);
    const dai_painted_sky sky = dawn(0);
    dai_render_painted_sky(s.r, &sky);
    dai_water_desc w = lake(3);
    w.ripple_size = 4;
    dai_render_water(s.r, &w);
    auto seen_from = [&](float x) {
        s.look({ x, 2, 6 }, { x, 0, 0 });
        return s.draw(1);
    };
    // one repeat of each map low quality scrolls, and a hundred of the finest wave
    const double apart = difference(seen_from(0), seen_from(100));
    CHECK(apart > 1, "the same waves lie a hundred metres further: %f", apart);
    clear(s);
}

Rgb slope_seen(Stage &s, float steepness, float height) {
    const uint32_t N = 65;
    std::vector<float> heights((size_t)N * N);
    for (uint32_t z = 0; z < N; ++z)
        for (uint32_t x = 0; x < N; ++x) heights[(size_t)z * N + x] = steepness * ((float)x - N / 2);
    dai_terrain_desc d = {};
    d.heights = heights.data(); d.samples = N; d.spacing = 1;
    d.origin = { -32, height, -32 };
    for (auto &l : d.layers) l.color = { 0.1f, 0.3f, 0.1f };
    d.layers[3].color = { 0.02f, 0.02f, 0.02f };
    CHECK(dai_render_terrain(s.r, &d) == DAI_OK, "terrain: %s", dai_render_last_error(s.r));
    s.look({ 0, height + 25, 20 }, { 0, height, 0 }, 40);
    const Picture p = s.draw(1);
    return mean(p, WIDTH / 4, HEIGHT / 4, WIDTH * 3 / 4, HEIGHT * 3 / 4);
}

void check_ground_look(Stage &s) {
    dai_render_ambient(s.r, { 1, 1, 1 }, { 1, 1, 1 }, 0.5f);
    dai_ground_look look = {};
    look.snow = 1;
    look.low_snow = 0.1f;
    for (const char *quality : { "quality=low", "quality=high" }) {
        s.effects(quality);
        dai_render_ground_look(s.r, nullptr);
        const Rgb bare = slope_seen(s, 0, 1000);
        dai_render_ground_look(s.r, &look);
        const Rgb flat = slope_seen(s, 0, 1000), wall = slope_seen(s, 3, 1000), valley = slope_seen(s, 0, -600);
        CHECK(flat.sum() > 1.3 * bare.sum(), "%s: snow %f, none %f", quality, flat.sum(), bare.sum());
        CHECK(flat.sum() > 1.3 * wall.sum(), "%s: flat %f, wall %f", quality, flat.sum(), wall.sum());
        CHECK(flat.sum() > 1.3 * valley.sum(), "%s: summit %f, valley %f", quality, flat.sum(), valley.sum());
    }
    // Rock is a layer like the others: broken, stained and overgrown only where it is steep.
    dai_render_ground_look(s.r, nullptr);
    const Rgb smooth = slope_seen(s, 1.6f, 0), meadow = slope_seen(s, 0, 0);
    look = {};
    look.relief = look.stains = 1;
    dai_render_ground_look(s.r, &look);
    const Rgb broken = slope_seen(s, 1.6f, 0);
    CHECK(broken.sum() < 0.9 * smooth.sum(), "broken %f, smooth %f", broken.sum(), smooth.sum());
    CHECK(slope_seen(s, 0, 0).sum() == meadow.sum(), "level ground changed with the rock");
    look.stains = 0;
    dai_render_ground_look(s.r, &look);
    const Rgb clean = slope_seen(s, 1.6f, 0);
    look.growth = 1;
    look.ledge = 0.3f;
    dai_render_ground_look(s.r, &look);
    CHECK(slope_seen(s, 1.6f, 0).sum() != clean.sum(), "nothing grows on the ledges");
    dai_render_ground_look(s.r, nullptr);
    dai_render_terrain(s.r, nullptr);
    dai_render_ambient(s.r, { 0, 0, 0 }, { 0, 0, 0 }, 0);
    clear(s);
}

void check_probe_reach(Stage &s) {
    dai_render_ambient(s.r, { 0, 0, 1 }, { 0, 0, 1 }, 1);
    // a red wall three kilometres away, behind the camera
    s.add(DAI_MESH_BOX, { 0, 0, 3000 }, { 4000, 4000, 1 }, { 1, 0, 0 }, 0, 1);
    dai_reflection_probe probe = { { 0, 0, 0 }, { 0, 0, 0, 1 }, { 40, 40, 40 } };
    CHECK(dai_render_reflection_probes(s.r, &probe, 1, s.things.data(), 1) == DAI_OK, "probe: %s", dai_render_last_error(s.r));
    s.add(DAI_MESH_BOX, { 0, 0, -2 }, { 5, 5, 0.1f }, { 1, 1, 1 }, s.material(0.05f, 1));
    s.look({ 0, 0, 5 }, { 0, 0, 0 });
    s.effects("reflections=off");
    const Rgb mirror = s.draw(1).middle();
    CHECK(mirror.r > 2 * mirror.b, "the mirror shows %f %f %f", mirror.r, mirror.g, mirror.b);
    dai_render_reflection_probes(s.r, nullptr, 0, nullptr, 0);
    dai_render_ambient(s.r, { 0, 0, 0 }, { 0, 0, 0 }, 0);
    clear(s);
}

void check_lens_shift(Stage &s) {
    s.look({ 0, 0, 5 }, { 0, 0, 0 });
    s.add(DAI_MESH_BOX, { 0, 0, 0 }, { 0.2f, 0.2f, 0.2f }, { 1, 1, 1 }, 0, 1);
    CHECK(s.draw(1).middle().g > 100, "the box is not in the middle");
    dai_render_lens_shift(s.r, 0, 0.5f);
    const Picture up = s.draw(1);
    CHECK(up.middle().g < 10, "the picture did not move");
    CHECK(up.at(WIDTH / 2, HEIGHT * 3 / 4).g > 100, "a view further up does not move the box down");
    dai_render_lens_shift(s.r, 0, 0);
    clear(s);
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) return 1;
    check_time(s);
    check_heaps(s);
    check_haze(s);
    check_lit_mist(s);
    check_waves(s);
    check_ground_look(s);
    check_probe_reach(s);
    check_lens_shift(s);
    dai_render_destroy(s.r);
    return finish("test_landscape");
}
