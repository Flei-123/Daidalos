// Daidalos - materials that let light through (dai_material_desc.transparency, translucency).
//
//   DAI_SHADER_DIR=shaders ./build/test_glass
//
//   [1] what is behind a pane shows through it, as far as the pane says
//   [2] a pane casts no shadow
//   [3] panes behind each other look the same in whatever order they are given
//   [4] a pane keeps its highlight, and in front of the sky it does not vanish
//   [6] what is black stays black behind clear glass, thin or thick, whatever its colour
//   [7] thick glass dims by its colour and depth instead of laying its colour over
//   [8] thick glass bends what is behind it, never what is in front of it
//   [9] rough glass blurs, and more so what is farther behind it
//  [10] a frame without bending glass has no pass for it
//  [11] thick panes behind each other show each other
//  [12] cracks grow in stages, [13] drops run with the time of the game
//  [14] what is inside of glass shows through it, wherever its origin is

#include "dai_render.h"
#include "dai_weather.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

// Glass that bends light when `thickness` is above 0.
dai_material thick(dai_renderer *r, float thickness, float roughness = 0.05f, float transparency = 0.95f) {
    dai_material_desc d = dai_material_desc_default();
    d.transparency = transparency;
    d.roughness = roughness;
    d.thickness = thickness;
    return dai_render_material_create(r, &d);
}

int at(const Picture &p, uint32_t x, uint32_t y, int channel) { return p[((size_t)y * WIDTH + x) * 4 + channel]; }

const dai_vec3 BLACK{ 0, 0, 0 }, WHITE{ 0.9f, 0.9f, 0.9f };

// The light of a room and of the sun falls on the glass as well.
void daylight(dai_renderer *r) {
    dai_render_sun(r, { 0, 1, 0.6f }, { 1, 1, 1 }, 1);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.3f);
}

void test_black(dai_renderer *r) {
    std::printf("[6] black\n");
    daylight(r);
    dai_material_desc paint = dai_material_desc_default();
    const dai_render_instance wall = board(-1, BLACK, dai_render_material_create(r, &paint));
    const int bare = middle(draw(r, { wall }))[1];
    for (const dai_vec3 tint : { WHITE, dai_vec3{ 0.36f, 0.48f, 0.44f } })
        for (float depth : { 0.0f, 0.01f, 0.05f })
            for (float transparency : { 0.86f, 0.95f, 1.0f }) {
                const Picture p = draw(r, { board(1, tint, thick(r, depth, 0.05f, transparency)), wall });
                // the 4 % that any glass mirrors of a bright room is all there may be
                CHECK(middle(p)[1] <= bare + 24, "%g m, %g clear: %d, bare %d", depth, transparency, middle(p)[1], bare);
            }
}

void test_tint(dai_renderer *r) {
    std::printf("[7] tint\n");
    const dai_vec3 green{ 0.5f, 0.9f, 0.6f };
    const dai_render_instance wall = board(-1, WHITE, 0);
    const Picture thin = draw(r, { board(1, green, thick(r, 0.002f)), wall }), deep = draw(r, { board(1, green, thick(r, 0.03f)), wall });
    CHECK(middle(thin)[0] > middle(deep)[0] + 60, "red through 2 mm: %d, 3 cm: %d", middle(thin)[0], middle(deep)[0]);
    CHECK(middle(deep)[1] > middle(deep)[0] + 60, "3 cm of green glass: red %d, green %d", middle(deep)[0], middle(deep)[1]);
}

// Column where the middle row turns from dark to light, WIDTH if nowhere.
uint32_t edge_of(const Picture &p) {
    for (uint32_t x = 0; x < WIDTH; ++x)
        if (at(p, x, HEIGHT / 2, 1) > 100) return x;
    return WIDTH;
}

// Pixels of the middle row that are neither dark nor light.
int blur_of(const Picture &p) {
    int between = 0;
    for (uint32_t x = 0; x < WIDTH; ++x) between += at(p, x, HEIGHT / 2, 1) > 60 && at(p, x, HEIGHT / 2, 1) < 190;
    return between;
}

// White from the middle of the picture to the right.
dai_render_instance right_half(float z) {
    dai_render_instance b = board(z, WHITE, 0);
    b.position.x = 4;
    return b;
}

void test_bend(dai_renderer *r) {
    std::printf("[8] bend\n");
    dai_render_instance slanted = board(1, WHITE, thick(r, 0.4f));
    const float half_turn = 0.35f;
    slanted.rotation = { 0, std::sin(half_turn), 0, std::cos(half_turn) };
    slanted.scale = { 1.2f, 4, 0.01f };
    const dai_render_instance dark = board(-1.2f, BLACK, 0);
    const uint32_t straight = edge_of(draw(r, { right_half(-1), dark })), bent = edge_of(draw(r, { slanted, right_half(-1), dark }));
    CHECK(std::abs((int)bent - (int)straight) >= 3, "the edge is at %u, without glass at %u", bent, straight);

    // a red post before the glass: beside it nothing of it may show
    dai_render_instance post = board(2.5f, RED, 0);
    post.scale = { 0.1f, 4, 0.01f };
    const Picture with = draw(r, { slanted, post, board(-1, WHITE, 0) });
    int stray = 0;
    for (uint32_t x = 0; x < WIDTH; ++x)
        if (std::abs((int)x - (int)WIDTH / 2) > 7 && at(with, x, HEIGHT / 2, 0) > at(with, x, HEIGHT / 2, 1) + 25) ++stray;
    CHECK(stray == 0, "%d pixels beside the post show it", stray);
}

void test_rough(dai_renderer *r) {
    std::printf("[9] rough\n");
    const dai_render_instance dark = board(-3.2f, BLACK, 0);
    const dai_render_instance frosted = board(1, WHITE, thick(r, 0.004f, 0.5f)), clear = board(1, WHITE, thick(r, 0.004f));
    const int sharp = blur_of(draw(r, { clear, right_half(-3), dark })), soft = blur_of(draw(r, { frosted, right_half(-3), dark }));
    const int touching = blur_of(draw(r, { frosted, right_half(0.95f), board(0.94f, BLACK, 0) }));
    CHECK(soft >= sharp + 4, "an edge behind frosted glass is %d pixels wide, behind clear %d", soft, sharp);
    CHECK(touching <= soft - 3, "what touches frosted glass is as blurred as what is far off: %d, %d", touching, soft);

    // only frosted glass fills the blurred pictures of what is behind: clear glass must not read what others left there
    draw(r, { frosted, board(-3, WHITE, 0) });
    const Picture almost = draw(r, { board(1, WHITE, thick(r, 0.004f, 0.1f)), board(-3, BLACK, 0) });
    CHECK(middle(almost)[1] < 60, "clear glass shows an older picture: %d", middle(almost)[1]);
}

bool has_pass(dai_renderer *r, const char *wanted) {
    double ms = 0;
    for (uint32_t i = 0; const char *name = dai_render_gpu_pass(r, i, &ms); ++i)
        if (!std::strcmp(name, wanted)) return true;
    return false;
}

void test_free(dai_renderer *r) {
    std::printf("[10] costs nothing unless it bends\n");
    const Scene panes = { board(1, GREY, material(r, 0.95f, 0.05f)), board(-1, GREY, 0) };
    for (int i = 0; i < 4; ++i) draw(r, panes);
    CHECK(!has_pass(r, "glass"), "thin panes make the frame stop");
    for (int i = 0; i < 4; ++i) draw(r, { board(1, GREY, thick(r, 0.02f)), board(-1, GREY, 0) });
    CHECK(has_pass(r, "glass"), "thick glass has no pass of its own");
}

// Thick panes behind each other: the near one has to show the far one.
void test_thick_order(dai_renderer *r) {
    std::printf("[11] thick panes behind each other\n");
    const dai_material m = thick(r, 0.03f);
    const dai_render_instance near = board(1, { 0.95f, 0.5f, 0.95f }, m), far = board(0, { 0.5f, 0.95f, 0.95f }, m), back = board(-1, WHITE, 0);
    const Picture both = draw(r, { near, far, back }), other = draw(r, { back, far, near }), one = draw(r, { near, back });
    CHECK(both == other, "the order in the list shows");
    CHECK(middle(both)[0] < middle(one)[0] - 40, "the far pane is not seen through the near one: red %d, alone %d", middle(both)[0], middle(one)[0]);
}

// Pixels that are clearly another colour.
int differing(const Picture &a, const Picture &b) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) n += std::abs(a[i + 1] - b[i + 1]) > 12;
    return n;
}

// The origin of what is inside may be nearer to the eye than that of its shell.
void test_inside(dai_renderer *r) {
    std::printf("[14] glass inside of glass\n");
    dai_render_instance jar = board(0, WHITE, thick(r, 0.01f)), jam = board(0.5f, { 0.95f, 0.3f, 0.3f }, thick(r, 0.02f), 0.5f);
    jar.scale = { 1, 1, 1 };
    jam.scale.z = 0.3f;
    const dai_render_instance wall = board(-2, WHITE, 0);
    const Picture alone = draw(r, { jam, wall }), closed = draw(r, { jam, jar, wall });
    CHECK(middle(alone)[0] > middle(alone)[1] + 40, "the jam is not red: %d %d", middle(alone)[0], middle(alone)[1]);
    CHECK(middle(closed)[0] > middle(closed)[1] + 40, "the jar hides it: %d %d", middle(closed)[0], middle(closed)[1]);
}

void test_cracks(dai_renderer *r) {
    std::printf("[12] cracks grow in stages\n");
    const dai_render_instance wall = board(-1, GREY, 0);
    const float near = 4.4f;        // the camera stands at 5: from farther off a pixel is wider than a crack
    dai_render_instance pane = board(near, WHITE, thick(r, 0.01f), 0.5f);
    const Picture whole = draw(r, { pane, wall });
    int before = 0;
    for (uint8_t cracks : { 100, 170, 255 }) {
        pane.cracks = cracks;
        const int changed = differing(draw(r, { pane, wall }), whole);
        CHECK(changed > before + 20, "%d of 255 cracks change %d pixels, fewer ones %d", cracks, changed, before);
        before = changed;
    }
    dai_material_desc d = dai_material_desc_default();
    d.transparency = 0.95f;
    d.cracks = 1;
    const Picture own = draw(r, { board(near, WHITE, dai_render_material_create(r, &d), 0.5f), wall });
    CHECK(differing(own, whole) > 200, "a cracked material looks whole");
}

void test_drops(dai_renderer *r) {
    std::printf("[13] drops run with the time of the game\n");
    dai_render_instance pane = board(4.8f, WHITE, thick(r, 0.005f), 0.3f);
    const Scene behind = { right_half(-1), board(-1.2f, BLACK, 0) };
    auto at_time = [&](uint8_t drops, float seconds) {
        const dai_weather weather{ 0, 0, seconds };
        dai_render_weather(r, &weather);
        pane.drops = drops;
        return draw(r, { pane, behind[0], behind[1] });
    };
    const Picture dry = at_time(0, 1), wet = at_time(255, 1), later = at_time(255, 3);
    CHECK(differing(wet, dry) > 40, "drops change %d pixels", differing(wet, dry));
    CHECK(differing(later, wet) > 5, "nothing runs down");
    CHECK(at_time(255, 1) == wet, "the same moment looks different the second time");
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
    test_black(r);
    test_tint(r);
    test_bend(r);
    test_rough(r);
    test_free(r);
    test_thick_order(r);
    test_inside(r);
    test_cracks(r);
    test_drops(r);
    dai_render_destroy(r);
    std::printf("glass: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
