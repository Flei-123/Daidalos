// Daidalos - rain and wet ground (dai_weather.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_weather
//
//   [1] wet stone is darker and shows a glint of the lamp; dry weather is no change
//   [2] below a roof it stays dry, and it follows the roof when that moves
//   [3] rain falls: streaks that move with the clock and are the same at the same
//       second; none below a roof; a lamp lights them, but neither one in the hand
//       nor lightning makes them glare
//   [4] puddles lie on level ground, not on a wall
//   [5] rain adds light and takes none, in the light of a film too

#include "dai_weather.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const int WIDTH = 160, HEIGHT = 90;
typedef std::vector<uint8_t> Picture;   // RGBA
typedef std::vector<dai_render_instance> Scene;

dai_renderer *open_renderer(bool fine_light = false) {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.msaa = 4;
    desc.fine_light = fine_light;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return nullptr; }
    dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.5f);
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_fog(r, 0, { 0, 0, 0 });
    dai_render_exposure(r, 1);
    return r;
}

void weather(dai_renderer *r, float wetness, float rain = 0, float seconds = 0) {
    const dai_weather w{ wetness, rain, seconds };
    dai_render_weather(r, &w);
}

dai_render_instance slab(dai_vec3 at, dai_vec3 half, dai_material material) {
    dai_render_instance b = dai_render_instance_default();
    b.mesh = DAI_MESH_BOX;
    b.position = at;
    b.scale = half;
    b.color = { 0.6f, 0.6f, 0.6f };
    b.material = material;
    return b;
}

Picture draw(dai_renderer *r, const Scene &scene) {
    CHECK(dai_render_frame(r, scene.data(), (uint32_t)scene.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture p((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, p.data(), p.size());
    return p;
}

// Mean and spread of the brightness in the middle of one half of the picture.
struct Patch { float mean, spread; };
Patch patch(const Picture &p, float u, float v = 0.5f) {
    const int half = 14;
    float sum = 0, squares = 0;
    int n = 0;
    for (int y = (int)(v * HEIGHT) - half; y < (int)(v * HEIGHT) + half; ++y)
        for (int x = (int)(u * WIDTH) - half; x < (int)(u * WIDTH) + half; ++x, ++n) {
            const float value = p[(size_t)(y * WIDTH + x) * 4];
            sum += value;
            squares += value * value;
        }
    const float mean = sum / (float)n;
    return { mean, std::sqrt(std::fmax(squares / (float)n - mean * mean, 0.0f)) };
}

int different(const Picture &a, const Picture &b) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) n += std::abs((int)a[i] - (int)b[i]) > 2;
    return n;
}

void look_down(dai_renderer *r) { dai_render_camera(r, { 0, 8, 0.01f }, { 0, 0, 0 }, { 0, 0, -1 }, 50, 0.1f, 50); }

void test_ground(dai_renderer *r, dai_material stone) {
    std::printf("[1] wet ground\n");
    look_down(r);
    const Scene ground = { slab({ 0, -0.1f, 0 }, { 20, 0.1f, 20 }, stone) };
    const Picture before = draw(r, ground);
    weather(r, 1);
    const Picture wet = draw(r, ground);
    CHECK(patch(wet, 0.5f).mean < patch(before, 0.5f).mean * 0.8f, "wet %.1f, dry %.1f", patch(wet, 0.5f).mean,
          patch(before, 0.5f).mean);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0);
    const dai_light lamp = dai_light_point({ 0, 6, 0 }, { 1, 1, 1 }, 10, 20);
    dai_render_lights(r, &lamp, 1);
    const float glint = patch(draw(r, ground), 0.5f).spread;
    weather(r, 0);
    CHECK(glint > patch(draw(r, ground), 0.5f).spread * 2 + 3, "no glint of the lamp: %.1f", glint);
    dai_render_lights(r, nullptr, 0);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.5f);
    dai_render_weather(r, nullptr);
    CHECK(draw(r, ground) == before, "dry again is not as before");
}

void test_roof(dai_renderer *r, dai_material stone) {
    std::printf("[2] below a roof\n");
    // from the side, so that the roof does not hide the ground
    dai_render_camera(r, { 0, 2.5f, 9 }, { 0, 0, 0 }, { 0, 1, 0 }, 50, 0.1f, 50);
    Scene scene = { slab({ 0, -0.1f, 0 }, { 20, 0.1f, 20 }, stone), slab({ -3, 5, 0 }, { 3, 0.05f, 4 }, stone) };
    weather(r, 0);
    const Picture dry = draw(r, scene);
    weather(r, 1);
    const Picture wet = draw(r, scene);
    CHECK(std::fabs(patch(wet, 0.25f).mean - patch(dry, 0.25f).mean) < 1.5f, "below the roof: %.1f, dry %.1f",
          patch(wet, 0.25f).mean, patch(dry, 0.25f).mean);
    CHECK(patch(wet, 0.75f).mean < patch(dry, 0.75f).mean - 8, "beside the roof: %.1f, dry %.1f",
          patch(wet, 0.75f).mean, patch(dry, 0.75f).mean);
    scene[1].position.x = 3;
    const Picture moved = draw(r, scene);
    CHECK(patch(moved, 0.25f).mean < patch(dry, 0.25f).mean - 8 && patch(moved, 0.75f).mean > patch(wet, 0.75f).mean + 8,
          "the dry patch stayed: %.1f %.1f", patch(moved, 0.25f).mean, patch(moved, 0.75f).mean);
}

void test_rain(dai_renderer *r, dai_material stone) {
    std::printf("[3] falling rain\n");
    dai_render_camera(r, { 0, 1.7f, 0 }, { 0, 1.7f, -5 }, { 0, 1, 0 }, 60, 0.1f, 50);
    const Scene none, roof = { slab({ 0, 6, 0 }, { 18, 0.1f, 18 }, stone) };
    weather(r, 0, 0);
    const Picture clear = draw(r, none);
    weather(r, 0, 1, 2.0f);
    const Picture rain = draw(r, none);
    const int streaks = different(clear, rain);
    CHECK(streaks > 60 && streaks < WIDTH * HEIGHT / 2, "%d pixels of rain", streaks);
    weather(r, 0, 1, 2.05f);
    CHECK(different(rain, draw(r, none)) > streaks / 2, "the rain stands still");
    weather(r, 0, 1, 2.0f);
    CHECK(draw(r, none) == rain, "the same second draws another rain");
    const dai_light lamp = dai_light_point({ 0, 2, -4 }, { 1, 1, 1 }, 20, 8);
    dai_render_lights(r, &lamp, 1);
    CHECK(patch(draw(r, none), 0.5f).mean > patch(rain, 0.5f).mean + 0.5f, "the lamp does not light the rain");
    dai_render_lights(r, nullptr, 0);
    const Picture covered = draw(r, roof);
    weather(r, 0, 0);
    CHECK(different(covered, draw(r, roof)) == 0, "it rains through the roof");
}

// Share of the picture to which the rain adds so much light that it hides what is behind it.
float glare(const Picture &clear, const Picture &rain) {
    const int GLARING = 64;     // of 255
    int n = 0;
    for (size_t i = 0; i < rain.size(); i += 4) n += rain[i] - clear[i] > GLARING;
    return (float)n / (float)(WIDTH * HEIGHT);
}

void test_glare(dai_renderer *r) {
    std::printf("[3] rain does not blind\n");
    const float MOST = 0.004f;
    dai_render_camera(r, { 0, 1.7f, 0 }, { 0, 1.7f, -5 }, { 0, 1, 0 }, 60, 0.1f, 50);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.02f);
    dai_render_exposure(r, 1.75f);
    const dai_light in_hand = dai_light_spot({ 0.2f, 1.5f, -0.6f }, { 0, -0.05f, -1 }, { 1, 1, 1 }, 20, 22, 20, 40);
    for (const bool lightning : { false, true }) {
        dai_render_lights(r, &in_hand, lightning ? 0 : 1);
        dai_render_sun(r, { 0.5f, 0.6f, 0.5f }, { 1, 1, 1 }, lightning ? 1.6f : 0.0f);
        weather(r, 0, 0);
        const Picture clear = draw(r, {});
        weather(r, 0, 1, 2.0f);
        const Picture rain = draw(r, {});
        CHECK(glare(clear, rain) <= MOST, "%s: %.4f of the picture glares", lightning ? "lightning" : "lamp", glare(clear, rain));
        CHECK(different(clear, rain) > 60, "%s: it hardly rains", lightning ? "lightning" : "lamp");
    }
    dai_render_lights(r, nullptr, 0);
    dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.5f);
    dai_render_exposure(r, 1);
    weather(r, 0);
}

void test_puddles(dai_renderer *r, dai_material stone) {
    std::printf("[4] puddles\n");
    weather(r, 1);
    dai_render_camera(r, { 0, 24, 0.01f }, { 0, 0, 0 }, { 0, 0, -1 }, 50, 0.1f, 50);
    const float level = patch(draw(r, { slab({ 0, -0.1f, 0 }, { 20, 0.1f, 20 }, stone) }), 0.5f).spread;
    dai_render_camera(r, { 0, 0, 24 }, { 0, 0, 0 }, { 0, 1, 0 }, 50, 0.1f, 50);
    const float wall = patch(draw(r, { slab({ 0, 0, -0.1f }, { 20, 20, 0.1f }, stone) }), 0.5f).spread;
    CHECK(level > 1.0f && wall < level * 0.5f, "spread on the ground %.2f, on a wall %.2f", level, wall);
}

void test_streaks_are_light() {
    std::printf("[5] rain in the light of a film\n");
    dai_renderer *r = open_renderer(true);
    if (!r) return;
    dai_render_clear_color(r, 0.4f, 0.4f, 0.4f);
    dai_render_camera(r, { 0, 1.7f, 0 }, { 0, 1.7f, -5 }, { 0, 1, 0 }, 60, 0.1f, 50);
    const Picture clear = draw(r, {});
    weather(r, 0, 1, 2.0f);
    const Picture rain = draw(r, {});
    int darker = 0;
    for (size_t i = 0; i < rain.size(); ++i) darker += rain[i] + 1 < clear[i];
    CHECK(darker == 0, "%d values became darker", darker);
    CHECK(different(clear, rain) > 60, "it does not rain");
    dai_render_destroy(r);
}

} // namespace

int main() {
    dai_renderer *r = open_renderer();
    if (!r) return 1;
    dai_material_desc d = dai_material_desc_default();
    d.roughness = 0.9f;
    const dai_material stone = dai_render_material_create(r, &d);
    test_ground(r, stone);
    test_roof(r, stone);
    test_rain(r, stone);
    test_glare(r);
    test_puddles(r, stone);
    dai_render_destroy(r);
    test_streaks_are_light();
    std::printf("weather: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
