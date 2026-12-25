// Daidalos - scattered copies and their far stage.
//
//   DAI_SHADER_DIR=shaders ./build/test_scatter
//
//   [1] a scatter draws what the same instances one by one draw
//   [2] what the camera does not see is not drawn, by cells and by copies
//   [3] distance lowers the triangles, down to the far card
//   [4] the card looks like the model: colour, coverage, holes
//   [5] copies cast shadows, and one that is gone draws nothing

#include "dai_baked_light.h"
#include "dai_scatter.h"
#include "land/far_card.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t W = 384, H = 216;

static std::vector<uint8_t> picture(dai_renderer *r, const std::vector<dai_render_instance> &list = {}) {
    CHECK(dai_render_frame(r, list.data(), (uint32_t)list.size()) == DAI_OK, "%s", dai_render_last_error(r));
    std::vector<uint8_t> px((size_t)W * H * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

static int different(const std::vector<uint8_t> &a, const std::vector<uint8_t> &b, int by) {
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4)
        n += std::abs(a[i] - b[i]) > by || std::abs(a[i + 1] - b[i + 1]) > by || std::abs(a[i + 2] - b[i + 2]) > by;
    return n;
}

static dai_render_part part(uint32_t mesh, uint32_t material, dai_vec3 at, dai_vec3 scale) {
    return { mesh, material, at, { 0, 0, 0, 1 }, scale };
}

static dai_material plain(dai_renderer *r, dai_vec3 color) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color = color;
    return dai_render_material_create(r, &d);
}

// A tree of a trunk and a crown.
static std::vector<dai_render_part> tree(dai_renderer *r) {
    return { part(DAI_MESH_CYLINDER, plain(r, { 0.3f, 0.15f, 0.05f }), { 0, 1, 0 }, { 0.2f, 1, 0.2f }),
             part(DAI_MESH_SPHERE, plain(r, { 0.05f, 0.4f, 0.05f }), { 0.3f, 3, 0 }, { 1.2f, 1.6f, 0.8f }) };
}

static std::vector<dai_scatter_place> field(int side, float apart) {
    std::vector<dai_scatter_place> places;
    for (int z = 0; z < side; ++z)
        for (int x = 0; x < side; ++x)
            places.push_back({ { ((float)x - side * 0.5f) * apart, 0, -(float)z * apart }, 0.7f * (float)(x + z),
                               0.8f + 0.1f * (float)(x % 5), 1 });
    return places;
}

static void look(dai_renderer *r, dai_vec3 eye, dai_vec3 at, float fov = 50) {
    dai_render_camera(r, eye, at, { 0, 1, 0 }, fov, 0.1f, 3000);
}

static void check_same_as_instances(dai_renderer *r, const std::vector<dai_render_part> &parts) {
    std::printf("[1] a scatter against instances\n");
    const std::vector<dai_scatter_place> places = field(6, 4);
    std::vector<dai_render_instance> one_by_one;
    for (const dai_scatter_place &p : places)
        for (const dai_render_part &piece : parts) {
            dai_render_instance in = dai_render_instance_default();
            const float s = std::sin(p.yaw), c = std::cos(p.yaw);
            const dai_vec3 v = piece.position;
            in.position = { p.position.x + (c * v.x + s * v.z) * p.scale, p.position.y + v.y * p.scale,
                            p.position.z + (c * v.z - s * v.x) * p.scale };
            in.rotation = { 0, std::sin(p.yaw / 2), 0, std::cos(p.yaw / 2) };
            in.scale = { piece.scale.x * p.scale, piece.scale.y * p.scale, piece.scale.z * p.scale };
            in.mesh = piece.mesh;
            in.material = piece.material;
            in.color = { 1, 1, 1 };
            one_by_one.push_back(in);
        }
    look(r, { 3, 6, 12 }, { 0, 1, -8 });
    const std::vector<uint8_t> expected = picture(r, one_by_one);
    const dai_scatter_desc d{ places.data(), (uint32_t)places.size(), parts.data(), (uint32_t)parts.size(), nullptr, nullptr, 0 };
    const dai_scatter s = dai_render_scatter_create(r, &d);
    const std::vector<uint8_t> got = picture(r);
    CHECK(s && different(expected, got, 2) == 0, "%d pixels differ", different(expected, got, 2));
    CHECK(dai_render_last_scattered(r, nullptr) == 36, "%u copies seen", dai_render_last_scattered(r, nullptr));
    dai_render_scatter_destroy(r, s);
    CHECK(different(picture(r), picture(r, one_by_one), 2) > 0, "a destroyed scatter is still drawn");
    CHECK(dai_render_scatter_create(r, nullptr) == 0, "a scatter out of nothing");
}

static void check_distance(dai_renderer *r, const std::vector<dai_render_part> &parts, const dai_render_part &card) {
    std::printf("[2, 3] culling and distance\n");
    const std::vector<dai_scatter_place> places = field(100, 6);
    const dai_scatter_desc d{ places.data(), (uint32_t)places.size(), parts.data(), (uint32_t)parts.size(), &card, nullptr, 0 };
    const dai_scatter s = dai_render_scatter_create(r, &d);
    uint32_t far_ones = 0;
    look(r, { 0, 3, 5 }, { 0, 2, -100 });
    picture(r);
    const uint32_t along = dai_render_last_scattered(r, &far_ones), along_triangles = dai_render_last_triangles(r);
    CHECK(along > 1000 && along < 9000 && far_ones > along / 2 && far_ones < along, "%u seen, %u of them far", along, far_ones);
    look(r, { 0, 3, 5 }, { 0, 2, 100 });
    picture(r);
    CHECK(dai_render_last_scattered(r, nullptr) < 40, "%u copies behind the camera", dai_render_last_scattered(r, nullptr));
    look(r, { 0, 900, 900 }, { 0, 0, -300 });
    picture(r);
    const uint32_t all = dai_render_last_scattered(r, &far_ones);
    CHECK(all == 10000 && far_ones == 10000, "%u seen from afar, %u far", all, far_ones);
    CHECK(dai_render_last_triangles(r) == 10000 * 10 && along_triangles > 10 * along, "%u triangles", dai_render_last_triangles(r));
    dai_render_scatter_destroy(r, s);
}

struct Patch {
    double red = 0, green = 0;
    int covered = 0;
};

static Patch measure(const std::vector<uint8_t> &px, const std::vector<uint8_t> &empty) {
    Patch p;
    for (size_t i = 0; i < px.size(); i += 4) {
        if (std::abs(px[i] - empty[i]) + std::abs(px[i + 1] - empty[i + 1]) < 12) continue;
        p.red += px[i];
        p.green += px[i + 1];
        ++p.covered;
    }
    p.red /= std::max(p.covered, 1);
    p.green /= std::max(p.covered, 1);
    return p;
}

static void check_card(dai_renderer *r, const std::vector<dai_render_part> &parts, const dai_render_part &card) {
    std::printf("[4] the card\n");
    const dai_scatter_place one{ { 0, 0, 0 }, 0, 1, 1 };
    const dai_vec3 eyes[3] = { { 0, 2, 60 }, { 60, 2, 0 }, { 0, 60, 6 } };
    for (const dai_vec3 &eye : eyes) {
        look(r, eye, { 0, 2, 0 }, 6);
        const std::vector<uint8_t> none = picture(r);
        const dai_scatter_desc model{ &one, 1, parts.data(), (uint32_t)parts.size(), nullptr, nullptr, 0 };
        const dai_scatter_desc flat{ &one, 1, parts.data(), (uint32_t)parts.size(), &card, nullptr, 0.001f };
        const dai_scatter a = dai_render_scatter_create(r, &model);
        const Patch real = measure(picture(r), none);
        dai_render_scatter_destroy(r, a);
        const dai_scatter b = dai_render_scatter_create(r, &flat);
        const Patch drawn = measure(picture(r), none);
        dai_render_scatter_destroy(r, b);
        const double size = (double)drawn.covered / std::max(real.covered, 1);
        CHECK(real.covered > 200 && size > 0.75 && size < 1.3, "from %g,%g,%g the card covers %d of %d pixels", eye.x, eye.y, eye.z,
              drawn.covered, real.covered);
        CHECK(std::fabs(drawn.green - real.green) < 45 && drawn.green > drawn.red, "green %g, the model has %g", drawn.green, real.green);
    }
}

// A picture made small loses thin twigs, and a forest its far trees.
static void check_small_cards(dai_renderer *r, const std::vector<dai_render_part> &parts, const dai_render_part &card) {
    std::vector<dai_scatter_place> places;
    for (int i = 0; i < 160; ++i) places.push_back({ { -76.0f + 8.0f * (float)(i % 20), 0, -40.0f + 10.0f * (float)(i / 20) }, (float)i, 1, 1 });
    look(r, { 0, 60, 110 }, { 0, 0, 0 }, 70);
    const std::vector<uint8_t> none = picture(r);
    int covered[2];
    for (const bool flat : { false, true }) {
        const dai_scatter_desc d{ places.data(), (uint32_t)places.size(), parts.data(), (uint32_t)parts.size(), flat ? &card : nullptr,
                                  nullptr, flat ? 0.001f : 0.0f };
        const dai_scatter s = dai_render_scatter_create(r, &d);
        covered[flat] = measure(picture(r), none).covered;
        dai_render_scatter_destroy(r, s);
    }
    // two crossed pictures are narrower than the model when seen from between them
    CHECK(covered[0] > 1000 && covered[1] > covered[0] * 11 / 20 && covered[1] < covered[0] * 5 / 4,
          "small cards cover %d pixels, the models %d", covered[1], covered[0]);
}

static void check_shadow(dai_renderer *r, const std::vector<dai_render_part> &parts, const dailand::FarCard &far) {
    const dai_render_part card = far.part(), caster = far.shadow();
    std::printf("[5] shadows\n");
    dai_render_instance floor = dai_render_instance_default();
    floor.mesh = DAI_MESH_PLANE;
    floor.scale = { 30, 1, 30 };
    // the copy stands outside the picture, only its shadow falls into it
    look(r, { 0, 12, 0.1f }, { 0, 0, 0 });
    const std::vector<uint8_t> bright = picture(r, { floor });
    const dai_scatter_place one{ { 9, 0, 0 }, 0, 2, 1 };
    int itself = 0;
    for (const float far_distance : { 1000.0f, 0.001f }) {     // as itself and as a card
        const dai_scatter_desc d{ &one, 1, parts.data(), (uint32_t)parts.size(), &card, &caster, far_distance };
        const dai_scatter s = dai_render_scatter_create(r, &d);
        const int dark = different(bright, picture(r, { floor }), 20);
        CHECK(dark > 300, "%d pixels in the shadow, far from %g m", dark, far_distance);
        if (!itself) itself = dark;
        CHECK(std::abs(dark - itself) < itself / 4, "the far shadow has %d pixels, the near one %d", dark, itself);
        dai_render_scatter_destroy(r, s);
    }
}

int main() {
    char err[256] = { 0 };
    const dai_render_desc desc{ W, H, 0, 1024, 0, 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 1; }
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.5f, 0.5f, 0.9f);
    dai_render_sun(r, { 0.7f, 0.7f, 0.1f }, { 1, 1, 1 }, 2);
    dai_render_shadow_extent(r, 30);

    const std::vector<dai_render_part> parts = tree(r);
    dailand::FarCard card;
    CHECK(dailand::make_far_card(r, parts.data(), (uint32_t)parts.size(), &card), "no far card");
    check_same_as_instances(r, parts);
    check_distance(r, parts, card.part());
    check_card(r, parts, card.part());
    check_small_cards(r, parts, card.part());
    check_shadow(r, parts, card);
    dailand::release_far_card(r, &card);
    CHECK(!card.mesh && !card.material && !card.picture, "the card is still held");
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
