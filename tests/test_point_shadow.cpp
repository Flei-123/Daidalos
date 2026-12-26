// Daidalos - shadows of point lamps (dai_light.shadow, src/rhi_vulkan_lamp_shadow.cpp).
//
//   DAI_SHADER_DIR=shaders ./build/test_point_shadow
//
//   [1] a wall stops the light on every side of the lamp, but only if the lamp is asked to
//   [2] no seam shows where two sides of the cube meet
//   [3] beside a spot lamp each keeps its own maps
//   [4] maps that nothing moved in stay as they are wherever the camera goes

#include "stage.hpp"

#include <algorithm>

namespace {

const dai_vec3 WHITE{ 0.8f, 0.8f, 0.8f }, LAMP{ 0, 0, 0 };

dai_vec3 scaled(dai_vec3 v, float s) { return { v.x * s, v.y * s, v.z * s }; }

dai_light bulb(uint32_t shadow, float intensity = 6) {
    dai_light l = dai_light_point(LAMP, { 1, 1, 1 }, intensity, 12);
    l.shadow = shadow;
    return l;
}

// Half extents of a slab whose thin way is `way`.
dai_vec3 slab(dai_vec3 way, float half) {
    return { way.x != 0 ? 0.02f : half, way.y != 0 ? 0.02f : half, way.z != 0 ? 0.02f : half };
}

// Brightness of a screen 3 m from the lamp, seen past the lamp, with or without a small
// board half way.
double behind_board(stage::Stage &s, dai_vec3 way, bool board, uint32_t shadow) {
    s.things.clear();
    s.add(DAI_MESH_BOX, scaled(way, 3), slab(way, 3), WHITE);
    if (board) s.add(DAI_MESH_BOX, scaled(way, 1.5f), slab(way, 0.4f), WHITE);
    s.lamps = { bulb(shadow) };
    // from the side, so that the board hides nothing of the middle
    const dai_vec3 aside = way.x != 0 ? dai_vec3{ 0, 2.4f, 0.1f } : dai_vec3{ 2.4f, 0, 0.1f };
    const dai_vec3 eye = { way.x * 1.2f + aside.x, way.y * 1.2f + aside.y, way.z * 1.2f + aside.z };
    s.look(eye, scaled(way, 3), 20);
    return s.draw(1).middle().sum();
}

void test_walls(stage::Stage &s) {
    std::printf("[1] walls\n");
    const dai_vec3 ways[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const dai_vec3 &way : ways) {
        const double open = behind_board(s, way, false, 1), hidden = behind_board(s, way, true, 1);
        const double unasked = behind_board(s, way, true, 0);
        CHECK(open > 60, "(%g %g %g) no light at all: %.1f", way.x, way.y, way.z, open);
        CHECK(hidden < 0.05 * open, "(%g %g %g) it shines through: %.1f of %.1f", way.x, way.y, way.z, hidden, open);
        CHECK(std::fabs(unasked - open) < 0.05 * open, "(%g %g %g) shadow without asking: %.1f of %.1f", way.x, way.y, way.z, unasked, open);
    }
}

// A floor below the lamp, wide enough to reach the lower sides of the cube.
void test_seams(stage::Stage &s) {
    std::printf("[2] seams\n");
    s.things.clear();
    s.add(DAI_MESH_BOX, { 0, -1, 0 }, { 6, 0.02f, 6 }, WHITE);
    s.look({ 0, 4, 0.01f }, { 0, -1, 0 }, 60);
    s.lamps = { bulb(1) };
    const stage::Picture with = s.draw(1);
    s.lamps = { bulb(0) };
    const stage::Picture without = s.draw(1);
    double worst = 0;
    for (size_t i = 0; i < with.px.size(); ++i) worst = std::max(worst, std::fabs(with.px[i] - without.px[i]));
    CHECK(with.middle().sum() > 60, "the floor is dark");
    CHECK(worst <= 3, "an open floor has shadows: %.0f of 255", worst);
}

void test_beside_spot(stage::Stage &s) {
    std::printf("[3] beside a spot\n");
    s.things.clear();
    s.add(DAI_MESH_BOX, { 0, -1, 0 }, { 6, 0.02f, 6 }, WHITE);
    s.add(DAI_MESH_BOX, { 0, -0.5f, 0 }, { 0.3f, 0.02f, 0.3f }, WHITE);
    s.look({ 3, 1.5f, 0 }, { 0, -1, 0 }, 14);
    s.lamps = { bulb(1) };
    const double by_bulb = s.draw(1).at(stage::WIDTH / 2, stage::HEIGHT / 2).sum();
    s.lamps = { dai_light_spot({ 0, 2, 0 }, { 0, -1, 0 }, { 1, 1, 1 }, 6, 12, 30, 40), bulb(1),
                dai_light_spot({ 0, 3, 0 }, { 0, -1, 0 }, { 1, 1, 1 }, 6, 12, 30, 40) };
    const double by_all = s.draw(1).at(stage::WIDTH / 2, stage::HEIGHT / 2).sum();
    s.lamps[1].shadow = 0;
    const double leaking = s.draw(1).at(stage::WIDTH / 2, stage::HEIGHT / 2).sum();
    CHECK(by_bulb < 15 && by_all < 15, "light under the board: %.1f from the bulb, %.1f from all", by_bulb, by_all);
    CHECK(leaking > by_all + 60, "the bulb without shadows lights nothing there: %.1f", leaking);
}

// A grid of quads, the coarser the later the level.
dai_mesh detailed_floor(dai_renderer *r) {
    static const uint32_t COUNTS[3] = { 16, 6, 1 };
    std::vector<dai_vertex> vertices[3];
    std::vector<uint32_t> indices[3];
    dai_mesh_lod_level levels[3] = {};
    for (int l = 0; l < 3; ++l) {
        const uint32_t n = COUNTS[l];
        for (uint32_t i = 0; i < (n + 1) * (n + 1); ++i) {
            dai_vertex v = {};
            v.position = { (float)(i % (n + 1)) / n - 0.5f, 0, (float)(i / (n + 1)) / n - 0.5f };
            v.normal = { 0, 1, 0 };
            vertices[l].push_back(v);
        }
        for (uint32_t i = 0; i < n * n; ++i) {
            const uint32_t a = i / n * (n + 1) + i % n;
            for (uint32_t corner : { a, a + n + 1, a + 1, a + 1, a + n + 1, a + n + 2 }) indices[l].push_back(corner);
        }
        levels[l].vertices = vertices[l].data(); levels[l].vertex_count = (uint32_t)vertices[l].size();
        levels[l].indices = indices[l].data(); levels[l].index_count = (uint32_t)indices[l].size();
        levels[l].screen_size = l == 0 ? 0.0f : l == 1 ? 0.3f : 0.1f;
    }
    return dai_render_mesh_create_lods(r, levels, 3);
}

// Shadow maps drawn for a picture from there, after one from elsewhere.
uint32_t maps_drawn(stage::Stage &s, dai_vec3 elsewhere, dai_vec3 eye) {
    uint32_t draws[2];
    for (uint32_t shadow = 0; shadow < 2; ++shadow) {
        s.lamps = { bulb(shadow), bulb(shadow) };
        s.lamps[1].position = { 3, 0, 0 };
        for (const dai_vec3 &from : { elsewhere, eye }) {
            s.look(from, { 1.5f, -1, 0 }, 60);
            s.draw(1);
        }
        draws[shadow] = dai_render_last_draws(s.r);
    }
    return draws[1] - draws[0];
}

void test_kept(stage::Stage &s) {
    std::printf("[4] kept maps\n");
    s.things.clear();
    const dai_mesh floor = detailed_floor(s.r);
    CHECK(floor != DAI_MESH_BOX, "no mesh");
    s.add(floor, { 1.5f, -1, 0 }, { 4, 1, 4 }, WHITE);
    const uint32_t farther = maps_drawn(s, { 1.5f, 3, 1 }, { 1.5f, 30, 1 });
    const uint32_t past_the_other = maps_drawn(s, { -2, 3, 1 }, { 5, 3, 1 });
    CHECK(farther == 0, "%u maps drawn again for a coarser level", farther);
    CHECK(past_the_other == 0, "%u maps drawn again when the other lamp got nearer", past_the_other);
}

}  // namespace

int main() {
    stage::Stage s;
    if (!s.open()) return 1;
    s.effects("tone_curve=neutral");
    dai_render_quality(s.r, DAI_QUALITY_HIGH);
    test_walls(s);
    test_seams(s);
    test_beside_spot(s);
    test_kept(s);
    dai_render_destroy(s.r);
    std::printf("point shadow: %d passed, %d failed\n", stage::g_pass, stage::g_fail);
    return stage::g_fail ? 1 : 0;
}
