// Daidalos - decals (include/dai_decals.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_decals
//
//   [1] a decal colours what is inside its box, and nothing beside, behind or turned away from it
//   [2] its picture stands upright, its alpha cuts it out
//   [3] roughness and relief of the material change the light
//   [4] opacity fades it, later ones lie on top
//   [5] it is on things of its own group only
//   [6] hundreds at once, the newest are kept
//   [7] on glass it covers what is behind the pane

#include "dai_decals.h"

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

const uint32_t WIDTH = 96, HEIGHT = 96;
typedef std::vector<uint8_t> Picture;   // RGBA
typedef std::vector<dai_decal> Decals;

dai_renderer *open_renderer() {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return nullptr; }
    // 4 m of the wall at z = 0 across the picture
    dai_render_camera(r, { 0, 0, 5 }, { 0, 0, 0 }, { 0, 1, 0 }, 43.6f, 0.1f, 50);
    dai_render_sun(r, { 0, 0, 1 }, { 1, 1, 1 }, 1);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 0.1f);
    dai_render_fog(r, 0, { 0, 0, 0 });
    dai_render_exposure(r, 1);
    dai_render_sky(r, 0);
    return r;
}

dai_render_instance board(float z, dai_material m = 0, uint16_t group = 0) {
    dai_render_instance b = dai_render_instance_default();
    b.mesh = DAI_MESH_BOX;
    b.position = { 0, 0, z - 0.01f };
    b.scale = { 3, 3, 0.01f };
    b.color = { 0.5f, 0.5f, 0.5f };
    b.material = m;
    b.decal_group = group;
    return b;
}

dai_decal decal(float x, float y, dai_vec3 color, float half = 0.5f) {
    dai_decal d{};
    d.position = { x, y, 0 };
    d.rotation = { 0, 0, 0, 1 };
    d.half_extent = { half, half, 0.1f };
    d.color = color;
    d.opacity = 1;
    return d;
}

Picture draw(dai_renderer *r, const std::vector<dai_render_instance> &scene, const Decals &decals) {
    dai_render_decals(r, decals.data(), (uint32_t)decals.size());
    CHECK(dai_render_frame(r, scene.data(), (uint32_t)scene.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture p((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, p.data(), p.size());
    return p;
}

// The pixel over a place on the wall.
const uint8_t *at(const Picture &p, float x, float y) {
    const int column = (int)((x + 2) / 4 * WIDTH), row = (int)((2 - y) / 4 * HEIGHT);
    return &p[((size_t)row * WIDTH + column) * 4];
}

bool red(const uint8_t *p) { return p[0] > 2 * p[1] + 20; }
bool blue(const uint8_t *p) { return p[2] > 2 * p[1] + 20; }

const dai_vec3 RED{ 0.8f, 0.02f, 0.02f }, BLUE{ 0.02f, 0.02f, 0.8f }, WHITE{ 1, 1, 1 };

void test_box(dai_renderer *r) {
    std::printf("[1] box\n");
    const Picture on = draw(r, { board(0) }, { decal(0.5f, 0.5f, RED) });
    CHECK(red(at(on, 0.5f, 0.5f)) && red(at(on, 0.1f, 0.9f)), "nothing on the wall: %d %d", at(on, 0.5f, 0.5f)[0], at(on, 0.5f, 0.5f)[1]);
    CHECK(!red(at(on, -0.1f, 0.5f)) && !red(at(on, 0.5f, 1.1f)), "it reaches beyond its box");
    CHECK(!red(at(draw(r, { board(-0.3f) }, { decal(0, 0, RED) }), 0, 0)), "it reaches deeper than its box");
    dai_decal away = decal(0, 0, RED);
    away.rotation = { 0, 1, 0, 0 };     // seen from the other side of the wall
    CHECK(!red(at(draw(r, { board(0) }, { away }), 0, 0)), "it shows on a surface that is turned away");
}

dai_material half_picture(dai_renderer *r) {
    // left half: top red, bottom blue; the right half is empty
    const uint32_t size = 64;
    std::vector<uint8_t> px(size * size * 4, 0);
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size / 2; ++x) {
            uint8_t *p = &px[(y * size + x) * 4];
            p[y < size / 2 ? 0 : 2] = 255;
            p[3] = 255;
        }
    dai_material_desc d = dai_material_desc_default();
    d.base_color_tex = dai_render_texture_create(r, px.data(), size, size, DAI_TEXTURE_COLOR_MAP);
    return dai_render_material_create(r, &d);
}

void test_picture(dai_renderer *r) {
    std::printf("[2] picture\n");
    dai_decal d = decal(0, 0, WHITE, 1);
    d.material = half_picture(r);
    const Picture p = draw(r, { board(0) }, { d });
    CHECK(red(at(p, -0.5f, 0.5f)), "the top of the picture is not at the top");
    CHECK(blue(at(p, -0.5f, -0.5f)), "the bottom of the picture is not at the bottom");
    const uint8_t *empty = at(p, 0.5f, 0.5f);
    CHECK(std::abs(empty[0] - empty[2]) < 4, "the empty half colours the wall: %d %d", empty[0], empty[2]);
}

// A scene is left: its pictures go, and the next one has no decals that would ask for others.
void test_picture_gone(dai_renderer *r) {
    std::printf("[3] picture gone\n");
    const std::vector<uint8_t> px(16 * 16 * 4, 200);
    dai_material_desc desc = dai_material_desc_default();
    desc.base_color_tex = dai_render_texture_create(r, px.data(), 16, 16, DAI_TEXTURE_COLOR_MAP);
    dai_decal d = decal(0, 0, WHITE, 1);
    d.material = dai_render_material_create(r, &desc);
    draw(r, { board(0) }, { d });
    dai_render_texture_destroy(r, desc.base_color_tex);
    draw(r, { board(0) }, {});
}

dai_material leaning(dai_renderer *r, uint8_t x) {
    const std::vector<uint8_t> px = { x, 128, 255, 255, x, 128, 255, 255, x, 128, 255, 255, x, 128, 255, 255 };
    dai_material_desc d = dai_material_desc_default();
    d.normal_tex = dai_render_texture_create(r, px.data(), 2, 2, DAI_TEXTURE_NORMAL_MAP);
    return dai_render_material_create(r, &d);
}

void test_light(dai_renderer *r) {
    std::printf("[4] light\n");
    const dai_vec3 grey{ 0.5f, 0.5f, 0.5f };
    dai_render_sun(r, { 1, 0, 1 }, { 1, 1, 1 }, 1);
    dai_decal towards = decal(0, 0, grey), away = towards;
    towards.material = leaning(r, 220);
    away.material = leaning(r, 36);
    const int lit = at(draw(r, { board(0) }, { towards }), 0, 0)[1], dark = at(draw(r, { board(0) }, { away }), 0, 0)[1];
    CHECK(lit > dark + 40, "leaning towards the sun %d, away from it %d", lit, dark);
    dai_render_sun(r, { 0, 0, 1 }, { 1, 1, 1 }, 1);

    dai_material_desc wet = dai_material_desc_default();
    wet.roughness = 0.15f;
    dai_decal film = decal(0, 0, { 0.02f, 0.02f, 0.02f }), matt = film;
    film.material = dai_render_material_create(r, &wet);
    const int shiny = at(draw(r, { board(0) }, { film }), 0, 0)[1], dull = at(draw(r, { board(0) }, { matt }), 0, 0)[1];
    CHECK(shiny > dull + 60, "the sun in a wet film %d, on a dry one %d", shiny, dull);
}

void test_layers(dai_renderer *r) {
    std::printf("[5] layers\n");
    dai_decal faint = decal(0, 0, RED);
    faint.opacity = 0.3f;
    const int bare = at(draw(r, { board(0) }, {}), 0, 0)[1], some = at(draw(r, { board(0) }, { faint }), 0, 0)[1];
    const int all = at(draw(r, { board(0) }, { decal(0, 0, RED) }), 0, 0)[1];
    CHECK(bare > some + 5 && some > all + 20, "green of the wall: bare %d, faint %d, covered %d", bare, some, all);
    CHECK(blue(at(draw(r, { board(0) }, { decal(0, 0, RED), decal(0, 0, BLUE) }), 0, 0)), "the later one lies below");
    CHECK(red(at(draw(r, { board(0) }, { decal(0, 0, BLUE), decal(0, 0, RED) }), 0, 0)), "the later one lies below");
}

void test_groups(dai_renderer *r) {
    std::printf("[6] groups\n");
    dai_decal d = decal(0, 0, RED);
    CHECK(!red(at(draw(r, { board(0, 0, 7) }, { d }), 0, 0)), "a decal of the world is on what moves through it");
    d.group = 7;
    CHECK(red(at(draw(r, { board(0, 0, 7) }, { d }), 0, 0)), "a decal is not on its own thing");
    CHECK(!red(at(draw(r, { board(0) }, { d }), 0, 0)), "a decal of a thing is on the world");
}

void test_many(dai_renderer *r) {
    std::printf("[7] many\n");
    Decals all(DAI_MAX_DECALS, decal(-1, -1, BLUE, 0.2f));
    all.push_back(decal(1, 1, RED, 0.2f));
    const Picture p = draw(r, { board(0) }, all);
    CHECK(red(at(p, 1, 1)) && blue(at(p, -1, -1)), "the newest of too many is lost");
    Decals strewn;
    for (int i = 0; i < 900; ++i) strewn.push_back(decal(-1.9f + 0.126f * (float)(i % 30), -1.9f + 0.126f * (float)(i / 30), RED, 0.07f));
    const Picture q = draw(r, { board(0) }, strewn);
    int covered = 0;
    for (size_t i = 0; i < q.size(); i += 4) covered += red(&q[i]);
    CHECK(covered > (int)(WIDTH * HEIGHT) * 8 / 10, "900 small ones cover %d of %d pixels", covered, WIDTH * HEIGHT);
}

void test_glass(dai_renderer *r) {
    std::printf("[8] glass\n");
    dai_material_desc clear = dai_material_desc_default();
    clear.transparency = 0.95f;
    clear.roughness = 0.05f;
    for (float thickness : { 0.0f, 0.02f }) {
        clear.thickness = thickness;
        const dai_render_instance pane = board(0, dai_render_material_create(r, &clear)), wall = board(-1);
        const Picture p = draw(r, { pane, wall }, { decal(0, 0, { 0.02f, 0.0f, 0.0f }) });
        CHECK(at(p, 0, 0)[1] + 40 < at(p, 1, 1)[1], "blood on a pane of %g m: %d, beside it %d", thickness, at(p, 0, 0)[1], at(p, 1, 1)[1]);
    }
}

}  // namespace

int main() {
    dai_renderer *r = open_renderer();
    if (!r) return 1;
    test_box(r);
    test_picture(r);
    test_picture_gone(r);
    test_light(r);
    test_layers(r);
    test_groups(r);
    test_many(r);
    test_glass(r);
    dai_render_destroy(r);
    std::printf("decals: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
