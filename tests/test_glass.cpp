// Daidalos - materials that let light through (dai_material_desc.transparency, translucency).
//
//   DAI_SHADER_DIR=shaders ./build/test_glass
//
//   [1] what is behind a pane shows through it, as far as the pane says
//   [2] a pane casts no shadow
//   [3] panes behind each other look the same in whatever order they are given
//   [4] a pane keeps its highlight, and in front of the sky it does not vanish

#include "dai_render.h"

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

const uint32_t WIDTH = 96, HEIGHT = 64;
typedef std::vector<uint8_t> Picture;   // RGBA
typedef std::vector<dai_render_instance> Scene;

dai_renderer *open_renderer() {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return nullptr; }
    dai_render_camera(r, { 0, 0, 5 }, { 0, 0, 0 }, { 0, 1, 0 }, 40, 0.1f, 50);
    dai_render_sun(r, { 0, 0.4f, 1 }, { 1, 1, 1 }, 1);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.1f);
    dai_render_fog(r, 0, { 0, 0, 0 });
    dai_render_exposure(r, 1);
    dai_render_sky(r, 0);
    return r;
}

dai_material material(dai_renderer *r, float transparency, float roughness = 0.9f) {
    dai_material_desc d = dai_material_desc_default();
    d.transparency = transparency;
    d.roughness = roughness;
    return dai_render_material_create(r, &d);
}

dai_render_instance board(float z, dai_vec3 color, dai_material m, float half = 4) {
    dai_render_instance b = dai_render_instance_default();
    b.mesh = DAI_MESH_BOX;
    b.position = { 0, 0, z };
    b.scale = { half, half, 0.01f };
    b.color = color;
    b.material = m;
    return b;
}

Picture draw(dai_renderer *r, const Scene &scene) {
    CHECK(dai_render_frame(r, scene.data(), (uint32_t)scene.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture p((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, p.data(), p.size());
    return p;
}

const uint8_t *middle(const Picture &p) { return &p[((size_t)HEIGHT / 2 * WIDTH + WIDTH / 2) * 4]; }

const dai_vec3 RED{ 0.8f, 0, 0 }, BLUE{ 0, 0, 0.8f }, GREY{ 0.5f, 0.5f, 0.5f };

void test_through(dai_renderer *r) {
    std::printf("[1] through\n");
    const Picture bare = draw(r, { board(-1, RED, 0) });
    const Picture clear = draw(r, { board(1, BLUE, material(r, 0.95f)), board(-1, RED, 0) });
    const Picture dim = draw(r, { board(1, BLUE, material(r, 0.4f)), board(-1, RED, 0) });
    const Picture solid = draw(r, { board(1, BLUE, material(r, 0)), board(-1, RED, 0) });
    CHECK(middle(clear)[0] > middle(bare)[0] * 0.85f, "clear glass: red %d of %d", middle(clear)[0], middle(bare)[0]);
    CHECK(middle(dim)[0] < middle(clear)[0] - 20 && middle(dim)[2] > middle(clear)[2] + 20,
          "tinted glass: %d %d, clear %d %d", middle(dim)[0], middle(dim)[2], middle(clear)[0], middle(clear)[2]);
    CHECK(middle(solid)[2] > middle(solid)[0] + 60, "a solid board: %d %d", middle(solid)[0], middle(solid)[2]);
}

void test_shadow(dai_renderer *r) {
    std::printf("[2] shadow\n");
    // off the line of sight, on the way of the sun
    auto blocker = [](dai_material m) {
        dai_render_instance b = board(1.5f, GREY, m, 0.6f);
        b.position.y = 1;
        return b;
    };
    const Picture lit = draw(r, { board(-1, GREY, 0) });
    const Picture glass = draw(r, { board(-1, GREY, 0), blocker(material(r, 0.9f)) });
    const Picture solid = draw(r, { board(-1, GREY, 0), blocker(0) });
    CHECK(middle(solid)[1] < middle(lit)[1] - 30, "the solid one casts none: %d, lit %d", middle(solid)[1], middle(lit)[1]);
    CHECK(middle(glass)[1] == middle(lit)[1], "the pane casts one: %d, lit %d", middle(glass)[1], middle(lit)[1]);
}

void test_order(dai_renderer *r) {
    std::printf("[3] order\n");
    const dai_material half = material(r, 0.5f);
    const dai_render_instance near = board(1, RED, half), far = board(0, BLUE, half), back = board(-1, GREY, 0);
    const Picture one = draw(r, { near, far, back }), other = draw(r, { back, far, near });
    CHECK(one == other, "the order in the list shows");
    CHECK(middle(one)[0] > middle(one)[2] + 10, "the near pane is behind the far one: %d %d", middle(one)[0], middle(one)[2]);
}

void test_highlight(dai_renderer *r) {
    std::printf("[4] highlight\n");
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_sun(r, { 0, 0, 1 }, { 1, 1, 1 }, 1);
    const Picture p = draw(r, { board(1, { 1, 1, 1 }, material(r, 1, 0.3f)) });
    CHECK(middle(p)[1] > 60, "no highlight on clear glass: %d", middle(p)[1]);
}

// A leaf against the sun glows, unless something stands behind it.
void test_leaf(dai_renderer *r) {
    std::printf("[5] leaf\n");
    dai_render_sun(r, { 0, 0, -1 }, { 1, 1, 1 }, 1);
    dai_material_desc thin = dai_material_desc_default();
    thin.translucency = 0.5f;
    const dai_material leaf = dai_render_material_create(r, &thin);
    const Picture solid = draw(r, { board(1, GREY, 0) }), glowing = draw(r, { board(1, GREY, leaf) });
    const Picture shaded = draw(r, { board(1, GREY, leaf), board(-1, GREY, 0) });
    CHECK(middle(glowing)[1] > middle(solid)[1] + 40, "no light comes through: %d, solid %d", middle(glowing)[1], middle(solid)[1]);
    CHECK(middle(shaded)[1] < middle(glowing)[1] - 40, "it glows in the shadow: %d, lit %d", middle(shaded)[1], middle(glowing)[1]);
}

}  // namespace

int main() {
    dai_renderer *r = open_renderer();
    if (!r) return 1;
    test_through(r);
    test_shadow(r);
    test_order(r);
    test_highlight(r);
    test_leaf(r);
    dai_render_destroy(r);
    std::printf("glass: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
