// Daidalos - scattered copies and their far stage.
//
//   DAI_SHADER_DIR=shaders ./build/test_scatter
//
//   [1] a scatter draws what the same instances one by one draw
//   [2] what the camera does not see is not drawn, by cells and by copies
//   [3] distance lowers the triangles, down to the far card
//   [4] the card looks like the model from every side and height: colour and coverage,
//       with holes smaller than a pixel, alone and in a wood
//   [5] copies cast shadows, and one that is gone draws nothing
//   [6] the card is the same however many cores draw it

#include "dai_baked_light.h"
#include "dai_scatter.h"
#include "dai_parallel.hpp"
#include "land/card_drawing.hpp"
#include "land/far_card.hpp"
#include "tone_curve.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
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
                               0.8f + 0.1f * (float)(x % 5), 1, 1, 0, 0 });
    return places;
}

static void look(dai_renderer *r, dai_vec3 eye, dai_vec3 at, float fov = 50) {
    dai_render_camera(r, eye, at, { 0, 1, 0 }, fov, 0.1f, 3000);
}

// `card` null: the model at any distance.
static dai_scatter plant(dai_renderer *r, const std::vector<dai_scatter_place> &places, const std::vector<dai_render_part> &parts,
                         const dailand::FarCard *card = nullptr, float far_distance = 0) {
    dai_scatter_desc d{};
    d.places = places.data();
    d.count = (uint32_t)places.size();
    d.parts = parts.data();
    d.part_count = (uint32_t)parts.size();
    d.far_distance = far_distance;
    if (card) card->describe(&d);
    return dai_render_scatter_create(r, &d);
}

static dai_quat product(const dai_quat &a, const dai_quat &b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
static dai_vec3 rotated(const dai_quat &q, const dai_vec3 &v) {
    const dai_quat p = product(product(q, { v.x, v.y, v.z, 0 }), { -q.x, -q.y, -q.z, q.w });
    return { p.x, p.y, p.z };
}

static void check_same_as_instances(dai_renderer *r, const std::vector<dai_render_part> &parts) {
    std::printf("[1] a scatter against instances\n");
    std::vector<dai_scatter_place> places = field(6, 4);
    for (size_t i = 0; i < places.size(); ++i) {
        places[i].width = 0.7f + 0.2f * (float)(i % 4);
        (i % 2 ? places[i].lean_x : places[i].lean_z) = 0.06f * (float)(i % 5);
    }
    std::vector<dai_render_instance> one_by_one;
    for (const dai_scatter_place &p : places)
        for (const dai_render_part &piece : parts) {
            dai_render_instance in = dai_render_instance_default();
            const float wide = p.scale * p.width;
            // Only one of the two leans at a time: around -z towards +x, around +x towards +z.
            const dai_quat lean{ std::sin(p.lean_z / 2), 0, -std::sin(p.lean_x / 2), std::cos((p.lean_x + p.lean_z) / 2) };
            in.rotation = product(lean, { 0, std::sin(p.yaw / 2), 0, std::cos(p.yaw / 2) });
            const dai_vec3 at = rotated(in.rotation, { piece.position.x * wide, piece.position.y * p.scale, piece.position.z * wide });
            in.position = { p.position.x + at.x, p.position.y + at.y, p.position.z + at.z };
            in.scale = { piece.scale.x * wide, piece.scale.y * p.scale, piece.scale.z * wide };
            in.mesh = piece.mesh;
            in.material = piece.material;
            in.color = { 1, 1, 1 };
            one_by_one.push_back(in);
        }
    look(r, { 3, 6, 12 }, { 0, 1, -8 });
    const std::vector<uint8_t> expected = picture(r, one_by_one);
    const dai_scatter s = plant(r, places, parts);
    const std::vector<uint8_t> got = picture(r);
    CHECK(s && different(expected, got, 2) == 0, "%d pixels differ", different(expected, got, 2));
    CHECK(dai_render_last_scattered(r, nullptr) == 36, "%u copies seen", dai_render_last_scattered(r, nullptr));
    dai_render_scatter_destroy(r, s);
    CHECK(different(picture(r), picture(r, one_by_one), 2) > 0, "a destroyed scatter is still drawn");
    CHECK(dai_render_scatter_create(r, nullptr) == 0, "a scatter out of nothing");
}

static void check_distance(dai_renderer *r, const std::vector<dai_render_part> &parts, const dailand::FarCard &card) {
    std::printf("[2, 3] culling and distance\n");
    const std::vector<dai_scatter_place> places = field(100, 6);
    const dai_scatter s = plant(r, places, parts, &card);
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
    // a side, for some the one next to it as well, and the top
    CHECK(dai_render_last_triangles(r) >= 10000 * 4 && dai_render_last_triangles(r) < 10000 * 6 && along_triangles > 10 * along, "%u triangles", dai_render_last_triangles(r));
    dai_render_scatter_destroy(r, s);
}

// What stands in the picture, whatever lies behind it: shown before black and before
// grey, a pixel tells how much of it is covered.
struct Patch {
    double covered = 0, light[3] = { 0, 0, 0 };     // pixels; per covered one
};

static double scene_light(uint8_t shown) { return daitone::aces_light(std::pow((float)shown / 255, daitone::GAMMA)); }

static std::vector<uint8_t> film_picture(dai_renderer *r, float background) {
    dai_render_clear_color(r, background, background, background);
    const uint32_t frames = 8;
    std::vector<uint8_t> px;
    for (uint32_t i = 0; i < frames; ++i) {
        dai_render_gather(r, i, frames);
        px = picture(r);
    }
    dai_render_gather(r, 0, 1);
    return px;
}

static Patch measure(dai_renderer *r) {
    const uint8_t GREY = 153;
    const std::vector<uint8_t> dark = film_picture(r, 0), bright = film_picture(r, GREY / 255.0f);
    Patch p;
    for (size_t i = 0; i < dark.size(); i += 4) {
        p.covered += 1 - (scene_light(bright[i]) - scene_light(dark[i])) / scene_light(GREY);
        for (size_t c = 0; c < 3; ++c) p.light[c] += scene_light(dark[i + c]);
    }
    for (double &light : p.light) light /= std::max(p.covered, 1.0);
    return p;
}

struct Pair {
    Patch model, card;
};
static Pair compare(dai_renderer *r, const std::vector<dai_scatter_place> &places, const std::vector<dai_render_part> &parts,
                    const dailand::FarCard &card) {
    Pair pair;
    for (const bool flat : { false, true }) {
        const dai_scatter s = plant(r, places, parts, flat ? &card : nullptr, flat ? 0.001f : 0.0f);
        (flat ? pair.card : pair.model) = measure(r);
        dai_render_scatter_destroy(r, s);
    }
    return pair;
}

// A crown of leaves with holes between them, lighter on its upper side.
static std::vector<dai_render_part> airy_tree(dai_renderer *r) {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
    uint32_t dice = 1;
    const auto chance = [&] { return (float)((dice = dice * 1664525u + 1013904223u) >> 16) / 65535.0f * 2 - 1; };
    for (int leaf = 0; leaf < 700; ++leaf) {
        const float up = chance() * 0.5f + 0.5f, wide = 1.3f * (1 - up) + 0.1f;
        const dai_vec3 at{ chance() * wide, 1 + 5 * up, chance() * wide };
        const float turn = chance() * 3.14f, lean = 0.6f + 0.4f * chance(), size = 0.13f;
        const dai_vec3 along{ std::cos(turn), 0, std::sin(turn) };
        const dai_vec3 across{ -along.z * lean, std::sqrt(1 - lean * lean * 0.9f), along.x * lean };
        const dai_vec3 normal{ along.y * across.z - along.z * across.y, along.z * across.x - along.x * across.z,
                               along.x * across.y - along.y * across.x };
        for (float side : { 1.0f, -1.0f }) {
            const uint32_t base = (uint32_t)vertices.size();
            const float corners[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
            for (const auto &c : corners) {
                dai_vertex v{};
                v.position = { at.x + (along.x * c[0] + across.x * c[1]) * size, at.y + across.y * c[1] * size,
                               at.z + (along.z * c[0] + across.z * c[1]) * size };
                v.normal = { normal.x * side, normal.y * side, normal.z * side };
                vertices.push_back(v);
            }
            for (uint32_t k : { 0u, 1u, 2u, 0u, 2u, 3u }) indices.push_back(base + (side > 0 ? k : (4 - k) % 4));
        }
    }
    const dai_mesh crown = dai_render_mesh_create(r, vertices.data(), (uint32_t)vertices.size(), indices.data(), (uint32_t)indices.size());
    return { part(DAI_MESH_CYLINDER, plain(r, { 0.3f, 0.15f, 0.05f }), { 0, 1, 0 }, { 0.1f, 1, 0.1f }),
             part(crown, plain(r, { 0.1f, 0.5f, 0.1f }), { 0, 0, 0 }, { 1, 1, 1 }) };
}

static void check_card(dai_renderer *r, const std::vector<dai_render_part> &parts, const dailand::FarCard &card, const char *name) {
    std::printf("[4] the card of the %s\n", name);
    for (const float height : { 2.0f, 20.0f, 45.0f })
        for (const float turn : { 0.0f, 0.39f, 0.9f, 2.5f }) {
            const float away = std::sqrt(3600 - height * height);
            look(r, { away * std::sin(turn), 2 + height, away * std::cos(turn) }, { 0, 2.8f, 0 }, 9);
            const Pair p = compare(r, { { { 0, 0, 0 }, 0, 1, 1 } }, parts, card);
            const double size = p.card.covered / p.model.covered;
            const double light = std::pow(p.card.light[1] / p.model.light[1], 1 / daitone::GAMMA);     // as the eye sees it
            CHECK(p.model.covered > 150 && size > 0.8 && size < 1.25, "from %g at %g m it covers %.2f of the model's %.0f pixels",
                  (double)turn, (double)height, size, p.model.covered);
            CHECK(light > 0.75 && light < 1.33, "from %g at %g m it is %.2f as bright", (double)turn, (double)height, light);
        }
}

// A picture made small loses thin twigs, and a forest its far trees.
static void check_small_cards(dai_renderer *r, const std::vector<dai_render_part> &parts, const dailand::FarCard &card) {
    std::vector<dai_scatter_place> places;
    for (int i = 0; i < 160; ++i) places.push_back({ { -76.0f + 8.0f * (float)(i % 20), 0, -40.0f + 10.0f * (float)(i / 20) }, (float)i, 1, 1 });
    look(r, { 0, 60, 110 }, { 0, 0, 0 }, 70);
    const Pair p = compare(r, places, parts, card);
    const double size = p.card.covered / p.model.covered;
    CHECK(p.model.covered > 1000 && size > 0.85 && size < 1.2, "small cards cover %.2f of the models' %.0f pixels", size, p.model.covered);
}

static void tone_curve(dai_renderer *r, const char *name) {
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    char err[128] = { 0 };
    CHECK(dai_effects_parse((std::string("tone_curve=") + name).c_str(), &fx, &quality, err, sizeof(err)), "%s", err);
    dai_render_effects(r, &fx);
}

static double light_of(uint8_t shown) {
    const double v = shown / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

// The light that is missing, in pixels of full shadow.
static double darker(const std::vector<uint8_t> &before, const std::vector<uint8_t> &after) {
    double sum = 0;
    for (size_t i = 0; i < before.size(); i += 4)
        sum += std::max(1 - light_of(after[i]) / light_of(std::max(before[i], (uint8_t)1)), 0.0);
    return sum;
}

static void check_shadow(dai_renderer *r, const std::vector<dai_render_part> &parts, const dailand::FarCard &card, const char *name) {
    std::printf("[5] shadows of the %s\n", name);
    dai_render_instance floor = dai_render_instance_default();
    floor.mesh = DAI_MESH_PLANE;
    floor.scale = { 30, 1, 30 };
    // the copy stands above the eye, only its shadow falls into the picture
    look(r, { 0, 12, 0.1f }, { 0, 0, 0 });
    tone_curve(r, "neutral");       // a straight one: a third of a shadow has to count a third
    const std::vector<uint8_t> bright = picture(r, { floor });
    const dai_scatter_place one{ { 18, 13, 2 }, 0.785f, 2, 1, 1, 0, 0 };     // half way between its wide and its narrow side
    double itself = 0;
    for (const float far_distance : { 1000.0f, 0.001f }) {     // as itself and as a card
        const dai_scatter s = plant(r, { one }, parts, &card, far_distance);
        const double dark = darker(bright, picture(r, { floor }));
        CHECK(dark > 50, "a shadow of %.0f pixels, far from %g m", dark, far_distance);
        if (itself <= 0) itself = dark;
        CHECK(std::fabs(dark - itself) < itself / 6, "the far shadow is worth %.0f pixels, the near one %.0f", dark, itself);
        dai_render_scatter_destroy(r, s);
    }
    tone_curve(r, "aces");
}

static std::vector<uint8_t> card_drawn_by(unsigned workers) {
    dailand::Piece piece;
    for (uint32_t i = 0; i < 300; ++i) {
        const float turn = (float)i * 2.4f, up = (float)i * 0.01f, x = std::cos(turn), z = std::sin(turn);
        for (const dai_vec3 &p : { dai_vec3{ x, up, z }, dai_vec3{ x * 0.6f, up, z * 0.6f }, dai_vec3{ x, up + 0.3f, z } }) {
            piece.indices.push_back((uint32_t)piece.corners.size());
            piece.corners.push_back({ p, { x, 0, z }, 0, 0 });
        }
    }
    dailand::Reach reach;
    reach.low = 0; reach.high = 3.3f; reach.wide = 1;
    daipar::set_workers(workers);
    dailand::CardDrawing drawing(reach);
    drawing.draw({ piece });
    std::vector<uint8_t> color, normal;
    CHECK(drawing.finish(&color, &normal), "nothing drawn by %u workers", workers);
    daipar::set_workers(0);
    color.insert(color.end(), normal.begin(), normal.end());
    return color;
}

int main() {
    CHECK(card_drawn_by(1) == card_drawn_by(8), "the card depends on the number of cores");
    char err[256] = { 0 };
    const dai_render_desc desc{ W, H, 0, 1024, 0, 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 1; }
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.5f, 0.5f, 0.9f);
    dai_render_sun(r, { 0.7f, 0.7f, 0.1f }, { 1, 1, 1 }, 2);
    dai_render_shadow_extent(r, 30);

    const std::vector<dai_render_part> parts = tree(r), airy = airy_tree(r);
    dailand::FarCard card, airy_card;
    CHECK(dailand::make_far_card(r, parts.data(), (uint32_t)parts.size(), &card), "no far card");
    CHECK(dailand::make_far_card(r, airy.data(), (uint32_t)airy.size(), &airy_card), "no far card of the airy tree");
    check_same_as_instances(r, parts);
    check_distance(r, parts, card);
    check_shadow(r, parts, card, "solid tree");
    check_shadow(r, airy, airy_card, "airy tree");
    check_card(r, parts, card, "solid tree");
    check_card(r, airy, airy_card, "airy tree");
    check_small_cards(r, airy, airy_card);
    dailand::release_far_card(r, &card);
    dailand::release_far_card(r, &airy_card);
    CHECK(!card.side.mesh && !card.side.material && !card.picture, "the card is still held");
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
