// Daidalos - the water surface.
//
//   DAI_SHADER_DIR=shaders ./build/test_water
//
//   [1] colour follows the depth over the terrain, the shore fades out, and
//       land above the water level is left alone
//   [2] an object above the water is mirrored at high quality only
//   [3] the same time gives the same picture, another time another one
//   [4] removing the water leaves the frame as it was without it

#include "dai_render.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t kW = 240, kH = 136, kSamples = 129;

typedef std::vector<uint8_t> Frame;
struct Pixel { int r, g, b; };

static Frame render(dai_renderer *r, const std::vector<dai_render_instance> &inst = {}) {
    Frame px((size_t)kW * kH * 4);
    CHECK(dai_render_frame(r, inst.data(), (uint32_t)inst.size()) == DAI_OK, "frame: %s",
          dai_render_last_error(r));
    dai_render_readback(r, px.data(), px.size());
    return px;
}

static Pixel pixel_at(const Frame &f, uint32_t x, uint32_t y) {
    const uint8_t *p = &f[((size_t)y * kW + x) * 4];
    return { p[0], p[1], p[2] };
}

static int difference(Pixel a, Pixel b) {
    return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b);
}

// A bed that falls evenly from dry land at -x to deep water at +x.
static void add_ramp(dai_renderer *r) {
    std::vector<float> h((size_t)kSamples * kSamples);
    for (uint32_t z = 0; z < kSamples; ++z)
        for (uint32_t x = 0; x < kSamples; ++x)
            h[(size_t)z * kSamples + x] = 3.0f - 9.0f * (float)x / (float)(kSamples - 1);
    dai_terrain_desc d = {};
    d.heights = h.data(); d.samples = kSamples; d.spacing = 0.5f;
    d.origin = { -32.0f, 0.0f, -32.0f };
    for (auto &l : d.layers) l.color = { 0.5f, 0.35f, 0.2f };
    CHECK(dai_render_terrain(r, &d) == DAI_OK, "terrain: %s", dai_render_last_error(r));
}

static dai_water_desc lake(float time) {
    dai_water_desc w = {};
    w.min_x = -32; w.max_x = 32; w.min_z = -32; w.max_z = 32;
    w.shallow_color = { 0.0f, 0.5f, 0.4f };
    w.deep_color = { 0.0f, 0.0f, 0.1f };
    w.deep_at = 4.0f;
    w.ripple_strength = 0.03f;
    w.flow = { 0.4f, 0.9f };
    w.time = time;
    return w;
}

static void look_down(dai_renderer *r) {
    dai_render_camera(r, { 0, 40, 0.01f }, { 0, 0, 0 }, { 0, 0, -1 }, 60.0f, 1.0f, 200.0f);
}

static void check_depth_and_shore(dai_renderer *r) {
    look_down(r);
    Frame dry = render(r);
    dai_water_desc w = lake(0);
    dai_render_water(r, &w);
    Frame wet = render(r);
    // screen x to world x: 46 m visible across 240 px, ramp crosses 0 at -10.7 m
    const uint32_t land = 40, shore = 67, shallow = 90, deep = 190, mid = kH / 2;
    CHECK(difference(pixel_at(dry, land, mid), pixel_at(wet, land, mid)) <= 3, "water drawn over land");
    int at_shore = difference(pixel_at(dry, shore, mid), pixel_at(wet, shore, mid));
    int out_deep = difference(pixel_at(dry, deep, mid), pixel_at(wet, deep, mid));
    CHECK(at_shore < out_deep / 2, "shore is not soft: %d at the edge, %d further out", at_shore, out_deep);
    Pixel s = pixel_at(wet, shallow, mid), d = pixel_at(wet, deep, mid);
    CHECK(s.g > d.g + 20, "colour does not follow depth: shallow green %d, deep %d", s.g, d.g);
}

static void check_reflection(dai_renderer *r) {
    dai_render_terrain(r, nullptr);
    dai_water_desc w = lake(0);
    w.ripple_strength = 0.0f;
    dai_render_water(r, &w);
    dai_render_camera(r, { 0, 4, 16 }, { 0, 1, 0 }, { 0, 1, 0 }, 60.0f, 0.5f, 200.0f);
    dai_material_desc md = dai_material_desc_default();
    md.base_color = { 0, 0, 0 };
    md.emissive = { 3.0f, 0.0f, 0.0f };
    dai_render_instance lamp = dai_render_instance_default();
    lamp.material = dai_render_material_create(r, &md);
    lamp.position = { 0, 3, 0 };
    lamp.scale = { 2, 2, 2 };
    // where the mirror image of the lamp lands, well below the lamp itself
    const uint32_t x = kW / 2, y = 101;
    dai_render_quality(r, DAI_QUALITY_MEDIUM);
    Pixel plain = pixel_at(render(r, { lamp }), x, y);
    dai_render_quality(r, DAI_QUALITY_HIGH);
    Pixel mirrored = pixel_at(render(r, { lamp }), x, y);
    CHECK(mirrored.r > plain.r + 30, "no mirror image at high quality: red %d, without %d", mirrored.r, plain.r);
    CHECK(plain.r < plain.b + 30, "medium quality mirrored a mesh: %d %d %d", plain.r, plain.g, plain.b);
    // the mirrored targets follow the frame's size
    CHECK(dai_render_resize(r, kW * 2, kH * 2) == DAI_OK, "resize up");
    CHECK(dai_render_frame(r, &lamp, 1) == DAI_OK, "frame after resize: %s", dai_render_last_error(r));
    CHECK(dai_render_resize(r, kW, kH) == DAI_OK, "resize back");
    Pixel again = pixel_at(render(r, { lamp }), x, y);
    CHECK(difference(again, mirrored) <= 3, "mirror image changed after resizing");
    dai_render_quality(r, DAI_QUALITY_MEDIUM);
}

static void check_time(dai_renderer *r) {
    add_ramp(r);
    look_down(r);
    dai_water_desc w = lake(2.0f);
    dai_render_water(r, &w);
    Frame first = render(r), second = render(r);
    CHECK(first == second, "the same time gave two different pictures");
    w.time = 3.5f;
    dai_render_water(r, &w);
    CHECK(render(r) != first, "the ripples do not move with time");
    // the drift is stored modulo one ripple repeat (9 m): at 10 s the z drift
    // wraps, and nothing may jump there
    w.time = 9.999f;
    dai_render_water(r, &w);
    Frame before_wrap = render(r);
    w.time = 10.001f;
    dai_render_water(r, &w);
    Frame after_wrap = render(r);
    long changed = 0;
    for (size_t i = 0; i < before_wrap.size(); ++i)
        if (std::abs(before_wrap[i] - after_wrap[i]) > 4) ++changed;
    CHECK(changed < 100, "the ripples jump when the drift wraps: %ld values changed", changed);
}

static void check_removal(dai_renderer *r) {
    look_down(r);
    dai_render_water(r, nullptr);
    Frame before = render(r);
    dai_water_desc w = lake(1.0f);
    dai_render_water(r, &w);
    CHECK(render(r) != before, "water changed nothing");
    dai_render_water(r, nullptr);
    CHECK(render(r) == before, "removing the water left a trace");
}

int main() {
    char err[256] = {0};
    dai_render_desc desc = {};
    desc.width = kW; desc.height = kH; desc.msaa = 4;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED: no Vulkan device (%s)\n0 passed, 0 failed\n", err);
        return 0;
    }
    dai_render_fog(r, 0.0f, { 0.5f, 0.55f, 0.6f });
    dai_render_sun(r, { 0.3f, 0.8f, 0.2f }, { 1, 1, 1 }, 1.5f);
    add_ramp(r);
    check_depth_and_shore(r);
    check_reflection(r);
    check_time(r);
    check_removal(r);
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
