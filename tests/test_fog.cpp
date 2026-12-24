// Daidalos - fog on the ground and the light in it (dai_render_ground_fog,
// dai_effects.light_shafts).
//
//   DAI_SHADER_DIR=shaders ./build/test_fog
//
//   [1] ground fog hides what stands low and far, not what is high or near
//   [2] a lamp and the sun light the fog; without fog, or on low, nothing changes
//   [3] something in front of the lamp throws its shadow into the air
//   [4] frames numbered by dai_render_moment average to a smooth beam

#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const int WIDTH = 160, HEIGHT = 90;
const char *const PLAIN = "light_shafts=off occlusion=off antialias=off bloom=off";
const char *const SHAFTS = "light_shafts=on occlusion=off antialias=off bloom=off";
typedef std::vector<uint8_t> Picture;   // RGBA
typedef std::vector<dai_render_instance> Scene;

dai_renderer *open_renderer(int msaa) {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.msaa = msaa;
    desc.shadow_size = 512;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) std::printf("renderer: %s\n", err);
    return r;
}

// Nothing shines and nothing is in the air.
void clear(dai_renderer *r) {
    dai_render_camera(r, { 0, 2, 12 }, { 0, 2, 0 }, { 0, 1, 0 }, 40, 0.1f, 200);
    dai_render_sun(r, { 0, 1, 0.2f }, { 1, 1, 1 }, 0);
    dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0);
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_sky(r, 0);
    dai_render_exposure(r, 1);
    dai_render_fog(r, 0, { 0, 0, 0 });
    dai_render_ground_fog(r, 0, 1);
    dai_render_lights(r, nullptr, 0);
}

void effects(dai_renderer *r, const char *text) {
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    char err[256] = { 0 };
    CHECK(dai_effects_parse(text, &fx, &quality, err, sizeof(err)), "%s", err);
    dai_render_quality(r, quality);
    dai_render_effects(r, &fx);
}

dai_render_instance box(dai_vec3 at, dai_vec3 half) {
    dai_render_instance b = dai_render_instance_default();
    b.mesh = DAI_MESH_BOX;
    b.position = at;
    b.scale = half;
    b.color = { 0.5f, 0.5f, 0.5f };
    return b;
}

Picture draw(dai_renderer *r, const Scene &scene) {
    CHECK(dai_render_frame(r, scene.data(), (uint32_t)scene.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture p((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, p.data(), p.size());
    return p;
}

// Mean brightness around a place given as shares of the picture.
float at(const Picture &p, float u, float v) {
    float sum = 0;
    for (int dy = -2; dy <= 2; ++dy)
        for (int dx = -2; dx <= 2; ++dx)
            sum += p[(size_t)(((int)(v * HEIGHT) + dy) * WIDTH + (int)(u * WIDTH) + dx) * 4];
    return sum / 25;
}

void test_layer(dai_renderer *r) {
    std::printf("[1] a layer on the ground\n");
    clear(r);
    effects(r, PLAIN);
    dai_render_fog(r, 0, { 0.5f, 0.5f, 0.5f });
    const Scene scene = { box({ 0, 3, 0 }, { 3, 3, 0.1f }) };
    const Picture before = draw(r, scene);
    dai_render_ground_fog(r, 0.3f, 0.7f);
    const Picture after = draw(r, scene);
    CHECK(at(before, 0.5f, 0.7f) < 1, "the wall is lit: %.1f", at(before, 0.5f, 0.7f));
    CHECK(at(after, 0.5f, 0.7f) > 3 * at(after, 0.5f, 0.2f) + 20, "low %.1f, high %.1f", at(after, 0.5f, 0.7f),
          at(after, 0.5f, 0.2f));
    dai_render_camera(r, { 0, 0.5f, 1.5f }, { 0, 0.5f, 0 }, { 0, 1, 0 }, 40, 0.1f, 200);
    CHECK(at(draw(r, scene), 0.5f, 0.5f) < at(after, 0.5f, 0.7f), "near is as foggy as far");
}

void test_light(dai_renderer *r) {
    std::printf("[2] light in the air\n");
    clear(r);
    const Scene scene = { box({ 0, -0.1f, 0 }, { 30, 0.1f, 30 }) };
    const dai_light lamp = dai_light_point({ 0, 2.5f, 0 }, { 1, 1, 1 }, 6, 8);
    dai_render_lights(r, &lamp, 1);
    effects(r, PLAIN);
    const Picture dark = draw(r, scene);
    effects(r, SHAFTS);
    CHECK(draw(r, scene) == dark, "clear air glows");
    dai_render_fog(r, 0.05f, { 0, 0, 0 });
    const Picture lit = draw(r, scene);
    CHECK(at(lit, 0.5f, 0.4f) > at(dark, 0.5f, 0.4f) + 15, "around the lamp %.1f, clear %.1f", at(lit, 0.5f, 0.4f),
          at(dark, 0.5f, 0.4f));
    CHECK(at(lit, 0.5f, 0.4f) > at(lit, 0.95f, 0.1f) + 10, "it is as bright far from the lamp");
    effects(r, "quality=low");
    const Picture low = draw(r, scene);
    effects(r, PLAIN);
    CHECK(low == draw(r, scene), "low draws light shafts");
    dai_render_lights(r, nullptr, 0);
    dai_render_sun(r, { 0, 1, 0.2f }, { 1, 1, 1 }, 1);
    const float without = at(draw(r, scene), 0.5f, 0.2f);
    effects(r, SHAFTS);
    CHECK(at(draw(r, scene), 0.5f, 0.2f) > without + 10, "the sun does not light the air: %.1f", without);
}

void test_shadow(dai_renderer *r) {
    std::printf("[3] shadows in the air\n");
    clear(r);
    effects(r, "quality=high light_shafts=on occlusion=off antialias=off bloom=off");
    dai_render_fog(r, 0.05f, { 0, 0, 0 });
    const dai_light lamp = dai_light_spot({ 0, 5, 0 }, { 0, -1, 0 }, { 1, 1, 1 }, 60, 12, 25, 35);
    dai_render_lights(r, &lamp, 1);
    const Scene open, roofed = { box({ 0, 3.5f, 0 }, { 2, 0.05f, 2 }) };
    const float lit = at(draw(r, open), 0.5f, 0.6f), shaded = at(draw(r, roofed), 0.5f, 0.6f);
    CHECK(lit > 20 && shaded < lit * 0.25f, "below the roof %.1f, without it %.1f", shaded, lit);
    dai_render_lights(r, nullptr, 0);
    dai_render_sun(r, { 0, 1, 0.01f }, { 1, 1, 1 }, 1);
    const float sunny = at(draw(r, open), 0.5f, 0.6f);
    const Scene hall = { box({ 0, 6, 0 }, { 14, 0.1f, 14 }) };
    const float below = at(draw(r, hall), 0.5f, 0.6f);
    CHECK(sunny > 20 && below < sunny * 0.5f, "below a large roof %.1f, in the sun %.1f", below, sunny);
}

// How far a pixel lies from the middle of its neighbours, averaged over the picture.
double roughness(const std::vector<double> &grey) {
    double sum = 0;
    for (int y = 0; y < HEIGHT; ++y)
        for (int x = 1; x + 1 < WIDTH; ++x) {
            const double *here = &grey[y * WIDTH + x];
            sum += std::fabs(here[0] - (here[-1] + here[1]) * 0.5);
        }
    return sum / (HEIGHT * (WIDTH - 2));
}

std::vector<double> average_of(dai_renderer *r, const Scene &scene, int frames, bool numbered) {
    std::vector<double> grey(WIDTH * HEIGHT, 0.0);
    for (int i = 0; i < frames; ++i) {
        dai_render_moment(r, numbered ? i + 1 : 1);
        const Picture px = draw(r, scene);
        for (size_t p = 0; p < grey.size(); ++p) grey[p] += (px[p * 4] + px[p * 4 + 1] + px[p * 4 + 2]) / (3.0 * frames);
    }
    dai_render_moment(r, 0);
    return grey;
}

void test_moments(dai_renderer *r) {
    std::printf("[4] averaged frames\n");
    clear(r);
    effects(r, "quality=high light_shafts=on occlusion=off antialias=off bloom=off");
    dai_render_fog(r, 0.05f, { 0, 0, 0 });
    const dai_light lamp = dai_light_spot({ 0, 5, 0 }, { 0, -1, 0 }, { 1, 1, 1 }, 12, 12, 25, 35);
    dai_render_lights(r, &lamp, 1);
    const Scene empty;
    const Picture before = draw(r, empty);
    const double same = roughness(average_of(r, empty, 8, false)), numbered = roughness(average_of(r, empty, 8, true));
    CHECK(numbered < same * 0.6, "roughness of the beam %.3f, with one pattern %.3f", numbered, same);
    CHECK(before == draw(r, empty), "number 0 is not the ordinary frame");
}

} // namespace

int main() {
    for (int msaa : { 1, 4 }) {
        dai_renderer *r = open_renderer(msaa);
        if (!r) return 1;
        test_layer(r);
        test_light(r);
        test_shadow(r);
        test_moments(r);
        dai_render_destroy(r);
    }
    std::printf("fog: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
