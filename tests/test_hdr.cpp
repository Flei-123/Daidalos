// Daidalos - HDR scene, one tone mapping pass.
//
//   DAI_SHADER_DIR=shaders ./build/test_hdr
//
//   [1] scene light above 1 survives and is mapped by exposure * ACES * gamma
//   [2] the clear colour reaches the screen as specified, inside the world
//       rectangle (scene target) and outside it (display target)
//   [3] overlays are not tone mapped
//   [4] the neutral curve keeps the hue of bright colours, the film curve pales them
//       to white, and under each curve a display and the clear colour come out in
//       their own colours

#include "daidalos.h"
#include "dai_effects.h"
#include "dai_render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t kW = 160, kH = 90;

struct Pixel { int r, g, b; };

static Pixel pixel_at(dai_renderer *r, uint32_t x, uint32_t y) {
    std::vector<uint8_t> px((size_t)kW * kH * 4);
    dai_render_readback(r, px.data(), px.size());
    const uint8_t *p = &px[((size_t)y * kW + x) * 4];
    return { p[0], p[1], p[2] };
}

static int displayed(float scene, float exposure) {
    float x = scene * exposure;
    float y = (x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f);
    return (int)std::lround(255.0f * std::pow(std::fmin(y, 1.0f), 1.0f / 2.2f));
}

static void check_exposure(dai_renderer *r) {
    dai_material_desc md = dai_material_desc_default();
    md.base_color = { 0, 0, 0 };
    md.emissive = { 4.0f, 1.5f, 0.5f };
    dai_render_instance wall = dai_render_instance_default();
    wall.material = dai_render_material_create(r, &md);
    wall.scale = { 20, 20, 1 };
    for (float exposure : { 0.25f, 1.0f }) {
        dai_render_exposure(r, exposure);
        dai_render_frame(r, &wall, 1);
        Pixel p = pixel_at(r, kW / 2, kH / 2);
        int want_r = displayed(4.0f, exposure), want_g = displayed(1.5f, exposure);
        // the specular ambient of a black surface adds a few percent
        CHECK(std::abs(p.r - want_r) <= 4, "exposure %.2f: red %d, want %d", exposure, p.r, want_r);
        CHECK(std::abs(p.g - want_g) <= 4, "exposure %.2f: green %d, want %d", exposure, p.g, want_g);
    }
}

static void check_clear_colour(dai_renderer *r) {
    dai_render_exposure(r, 0.4f);
    dai_render_clear_color(r, 0.3f, 0.5f, 0.7f);
    dai_render_world_clip(r, 0, 0, kW / 2.0f, (float)kH);
    dai_render_frame(r, nullptr, 0);
    Pixel in = pixel_at(r, 10, 10), out = pixel_at(r, kW - 10, 10);
    CHECK(std::abs(in.r - 77) <= 2 && std::abs(in.g - 128) <= 2 && std::abs(in.b - 179) <= 3,
          "clear inside the world: %d %d %d", in.r, in.g, in.b);
    CHECK(std::abs(out.r - 77) <= 1 && std::abs(out.g - 128) <= 1 && std::abs(out.b - 179) <= 1,
          "clear outside the world: %d %d %d", out.r, out.g, out.b);
    dai_render_world_clip(r, 0, 0, 0, 0);
}

static void check_overlay_is_untouched(dai_renderer *r) {
    dai_render_exposure(r, 3.0f);
    dai_render_clear_color(r, 0, 0, 0);
    // a horizontal line through the middle of the view
    const float line[6] = { -50, 0, 0, 50, 0, 0 };
    dai_render_lines(r, line, 2, 0.5f, 0.25f, 1.0f, 1.0f);
    dai_render_frame(r, nullptr, 0);
    bool found = false;
    for (uint32_t y = kH / 2 - 2; y <= kH / 2 + 2; ++y) {
        Pixel p = pixel_at(r, kW / 2, y);
        if (std::abs(p.r - 128) <= 1 && std::abs(p.g - 64) <= 1 && p.b >= 254) found = true;
    }
    CHECK(found, "line colour was changed on the way to the screen");
    dai_render_lines(r, nullptr, 0, 0, 0, 0, 0);
}

static void use_curve(dai_renderer *r, const char *name) {
    dai_effects fx{};
    CHECK(dai_effects_parse((std::string("bloom=off antialias=off tone_curve=") + name).c_str(), &fx, nullptr, nullptr, 0),
          "tone_curve=%s is not understood", name);
    dai_render_effects(r, &fx);
}

static Pixel shown_light(dai_renderer *r, dai_vec3 light) {
    dai_material_desc md = dai_material_desc_default();
    md.base_color = { 0, 0, 0 };
    md.emissive = light;
    dai_render_instance wall = dai_render_instance_default();
    wall.material = dai_render_material_create(r, &md);
    wall.scale = { 20, 20, 1 };
    dai_render_frame(r, &wall, 1);
    return pixel_at(r, kW / 2, kH / 2);
}

static float green_in_blue(Pixel p) { return std::pow((float)p.g / (float)p.b, 2.2f); }

static void check_neutral_curve(dai_renderer *r) {
    dai_render_exposure(r, 1.0f);
    const dai_vec3 blue{ 0.0f, 0.5f, 2.0f };
    use_curve(r, "aces");
    const Pixel film = shown_light(r, blue);
    use_curve(r, "neutral");
    const Pixel neutral = shown_light(r, blue), dim = shown_light(r, { 0.0f, 0.1f, 0.4f });
    CHECK(green_in_blue(film) > 0.55f, "ACES turned bright blue towards cyan until now: %.2f", green_in_blue(film));
    CHECK(green_in_blue(neutral) < 0.40f, "bright blue stays blue: %.2f", green_in_blue(neutral));
    CHECK(std::fabs(green_in_blue(dim) - 0.25f) < 0.03f, "dim colours are the light as it is: %.2f", green_in_blue(dim));
}

// How far a colour is from grey: 0 = grey, 1 = pure.
static float purity(Pixel p) {
    const int bright = std::max(p.r, std::max(p.g, p.b)), dark = std::min(p.r, std::min(p.g, p.b));
    return bright ? 1.0f - (float)dark / (float)bright : 0.0f;
}

static void check_film_curve(dai_renderer *r) {
    dai_render_exposure(r, 1.0f);
    const auto orange = [](float times) { return dai_vec3{ 1.0f * times, 0.35f * times, 0.05f * times }; };
    use_curve(r, "aces");
    const Pixel grey = shown_light(r, { 0.18f, 0.18f, 0.18f }), wall = shown_light(r, { 0.8f, 0.8f, 0.8f });
    const dai_vec3 blue_lamp{ 0.0f, 2.0f, 8.0f };
    const Pixel cyan = shown_light(r, blue_lamp);
    use_curve(r, "film");
    const Pixel film_grey = shown_light(r, { 0.18f, 0.18f, 0.18f }), film_wall = shown_light(r, { 0.8f, 0.8f, 0.8f });
    CHECK(std::abs(film_grey.g - grey.g) <= 8 && std::abs(film_wall.g - wall.g) <= 8,
          "as bright as the curve games use: grey %d, was %d; wall %d, was %d", film_grey.g, grey.g, film_wall.g, wall.g);
    float last = 1.0f;
    for (float times : { 0.5f, 2.0f, 8.0f, 32.0f }) {
        const Pixel lamp = shown_light(r, orange(times));
        CHECK(purity(lamp) < last, "an orange lamp %.1f times as bright is no paler: %d %d %d", times, lamp.r, lamp.g, lamp.b);
        CHECK(lamp.r >= lamp.g && lamp.g >= lamp.b, "and keeps its hue: %d %d %d", lamp.r, lamp.g, lamp.b);
        last = purity(lamp);
    }
    CHECK(last < 0.25f, "the brightest is nearly white: %.2f from grey", last);
    const Pixel pale = shown_light(r, blue_lamp);
    CHECK(cyan.r < 20 && pale.r > 180 && pale.b > pale.g, "a blue lamp pales instead of turning cyan: %d %d %d, was %d %d %d",
          pale.r, pale.g, pale.b, cyan.r, cyan.g, cyan.b);
}

static void check_display(dai_renderer *r, const char *curve) {
    const uint8_t colors[4][3] = { { 20, 40, 60 }, { 250, 250, 250 }, { 200, 90, 40 }, { 60, 120, 230 } };
    const float WHITE = 0.9f;
    use_curve(r, curve);
    const dai_texture screen = dai_render_display_create(r, 4, 4, WHITE);
    dai_material_desc md = dai_material_desc_default();
    md.name = "screen";
    dai_render_instance wall = dai_render_instance_default();
    wall.material = dai_render_material_create(r, &md);
    wall.scale = { 20, 20, 1 };
    dai_render_material_show(r, "screen", screen);
    for (const uint8_t *c : colors) {
        std::vector<uint8_t> picture;
        for (int i = 0; i < 16; ++i) picture.insert(picture.end(), c, c + 3);
        dai_render_display_write(r, screen, picture.data());
        dai_render_frame(r, &wall, 1);
        const Pixel p = pixel_at(r, kW / 2, kH / 2);
        CHECK(std::abs(p.r - c[0] * WHITE) <= 3 && std::abs(p.g - c[1] * WHITE) <= 3 && std::abs(p.b - c[2] * WHITE) <= 3,
              "%s: a display shows %d %d %d as %d %d %d", curve, c[0], c[1], c[2], p.r, p.g, p.b);
    }
    dai_render_material_show(r, "screen", 0);
    dai_render_texture_destroy(r, screen);
}

int main() {
    char err[256] = {0};
    dai_render_desc desc = {};
    desc.width = kW; desc.height = kH; desc.msaa = 1; desc.shadow_size = -1;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED: no Vulkan device (%s)\n0 passed, 0 failed\n", err);
        return 0;
    }
    dai_render_sky(r, 0);
    dai_render_fog(r, 0.0f, { 0, 0, 0 });
    dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0.0f);
    dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0.0f);
    dai_render_camera(r, { 0, 0, 10 }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.1f, 100.0f);
    check_exposure(r);
    check_clear_colour(r);
    check_overlay_is_untouched(r);
    check_neutral_curve(r);
    check_clear_colour(r);
    check_display(r, "aces");
    check_display(r, "neutral");
    check_film_curve(r);
    check_clear_colour(r);
    check_display(r, "film");
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
