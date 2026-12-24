// Daidalos - the glow around bright light (dai_effects.bloom).
//
//   DAI_SHADER_DIR=shaders ./build/test_bloom
//
//   [1] light spreads around a lamp, falls off with distance, follows its strength
//   [2] it is made from linear light: of two lamps that both show as plain white
//       the one that is brighter glows further
//   [3] low quality leaves the picture alone
//   [4] the two halves of a split screen do not light each other
//   [5] it survives a resize
//   [6] pixels that hold no number do not spread

#include "dai_render.h"

#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 320, HEIGHT = 180;
const float WHITE = 5.0f, LAMP = 400.0f;    // both are far beyond what a screen shows
const char *const GLOW = "bloom=on occlusion=off antialias=off spot_shadows=off";

struct Picture {
    uint32_t width, height;
    std::vector<uint8_t> px;
    // Mean brightness of the five pixels around a place, 0..255.
    float at(int x, int y) const {
        float sum = 0;
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx) sum += px[((size_t)(y + dy) * width + (size_t)(x + dx)) * 4 + 1];
        return sum / 25;
    }
    // Brightness that many pixels to the right of the middle.
    float beside(int distance) const { return at((int)width / 2 + distance, (int)height / 2); }
};

dai_renderer *open_renderer() {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return nullptr; }
    dai_render_camera(r, { 0, 0, 10 }, { 0, 0, 0 }, { 0, 1, 0 }, 40, 0.1f, 50);
    dai_render_sun(r, { 0, 1, 0 }, { 0, 0, 0 }, 0);
    dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0);
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_sky(r, 0);
    return r;
}

bool effects(dai_renderer *r, const std::string &text) {
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    char err[256] = { 0 };
    if (!dai_effects_parse(text.c_str(), &fx, &quality, err, sizeof(err))) {
        CHECK(false, "%s: %s", text.c_str(), err);
        return false;
    }
    dai_render_quality(r, quality);
    dai_render_effects(r, &fx);
    return true;
}

dai_material lamp(dai_renderer *r, float brightness) {
    dai_material_desc d = dai_material_desc_default();
    d.emissive = { brightness, brightness, brightness };
    return dai_render_material_create(r, &d);
}

// A ball of 11 pixels radius in the middle.
dai_render_instance ball_of(dai_material material) {
    dai_render_instance ball = dai_render_instance_default();
    ball.mesh = DAI_MESH_SPHERE;
    ball.scale = { 0.45f, 0.45f, 0.45f };
    ball.material = material;
    return ball;
}

Picture draw(dai_renderer *r, const std::vector<dai_render_instance> &balls) {
    CHECK(dai_render_frame(r, balls.data(), (uint32_t)balls.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture p{ dai_render_width(r), dai_render_height(r), {} };
    p.px.resize((size_t)p.width * p.height * 4);
    dai_render_readback(r, p.px.data(), p.px.size());
    return p;
}

Picture draw(dai_renderer *r, dai_material material) { return draw(r, { ball_of(material) }); }

void test_halo(dai_renderer *r, dai_material bright) {
    std::printf("[1] a halo\n");
    dai_render_effects(r, nullptr);
    const Picture plain = draw(r, bright);
    effects(r, GLOW);
    const Picture glow = draw(r, bright);
    CHECK(plain.beside(20) == 0 && glow.beside(20) > 20, "beside the lamp: %.1f, with bloom %.1f", plain.beside(20), glow.beside(20));
    CHECK(glow.beside(20) > glow.beside(35) && glow.beside(35) > glow.beside(70), "falls off: %.1f %.1f %.1f",
          glow.beside(20), glow.beside(35), glow.beside(70));
    effects(r, std::string(GLOW) + " bloom_strength=0.2");
    const float weak = draw(r, bright).beside(20);
    CHECK(weak > 0 && weak < glow.beside(20) * 0.8f, "a fifth of the strength: %.1f of %.1f", weak, glow.beside(20));
}

void test_linear(dai_renderer *r, dai_material white, dai_material bright) {
    std::printf("[2] linear light\n");
    effects(r, GLOW);
    const Picture dim = draw(r, white), strong = draw(r, bright);
    CHECK(dim.beside(0) > 240 && strong.beside(0) > 240, "both show as white: %.0f %.0f", dim.beside(0), strong.beside(0));
    CHECK(strong.beside(35) > dim.beside(35) * 3 + 10, "the brighter one glows further: %.1f, the other %.1f",
          strong.beside(35), dim.beside(35));
}

void test_levels(dai_renderer *r, dai_material bright) {
    std::printf("[3] quality levels\n");
    dai_render_effects(r, nullptr);
    const Picture plain = draw(r, bright);
    effects(r, "quality=low");
    CHECK(draw(r, bright).px == plain.px, "low draws a glow");
    effects(r, "quality=medium");
    CHECK(draw(r, bright).beside(20) > 20, "medium draws none");
}

void test_split(dai_renderer *r, dai_material bright) {
    std::printf("[4] split screen\n");
    effects(r, GLOW);
    const float half = WIDTH / 2.0f;
    dai_render_world_clip(r, 0, 0, half, HEIGHT);
    dai_render_camera2(r, { 0, 0, 10 }, { 0, 0, 20 }, { 0, 1, 0 }, 40);     // looks away
    dai_render_world_clip2(r, half, 0, half, HEIGHT);
    const Picture both = draw(r, bright);
    CHECK(both.at(WIDTH / 4 + 20, HEIGHT / 2) > 20, "no glow in the first half");
    CHECK(both.at(WIDTH / 2 + 5, HEIGHT / 2) < 1, "the other half is lit: %.1f", both.at(WIDTH / 2 + 5, HEIGHT / 2));
    dai_render_world_clip(r, 0, 0, 0, 0);
}

void test_resize(dai_renderer *r, dai_material bright) {
    std::printf("[5] resize\n");
    effects(r, GLOW);
    CHECK(dai_render_resize(r, WIDTH + 33, HEIGHT + 21) == DAI_OK, "resize failed");
    const Picture p = draw(r, bright);
    CHECK(p.beside(22) > 20 && p.at(4, 4) < p.beside(22), "after a resize: %.1f, corner %.1f", p.beside(22), p.at(4, 4));
}

// A model without normals or a script's 0/0 costs its own pixels, not the screen.
void test_broken_pixels(dai_renderer *r, dai_material bright) {
    std::printf("[6] pixels that are no number\n");
    effects(r, GLOW);
    dai_render_instance broken = ball_of(lamp(r, std::numeric_limits<float>::quiet_NaN()));
    broken.position.x = 1.5f;
    const Picture p = draw(r, { ball_of(bright), broken });
    CHECK(p.beside(0) > 240 && p.beside(-20) > 20, "the lamp beside it went dark: %.1f, its glow %.1f", p.beside(0),
          p.beside(-20));
}

} // namespace

int main() {
    dai_renderer *r = open_renderer();
    if (!r) return 1;
    const dai_material white = lamp(r, WHITE), bright = lamp(r, LAMP);
    test_halo(r, bright);
    test_linear(r, white, bright);
    test_levels(r, bright);
    test_split(r, bright);
    test_resize(r, bright);
    test_broken_pixels(r, bright);
    dai_render_destroy(r);
    std::printf("bloom: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
