// Edge-lit glass (include/dai_glow.h, emissive_rim of a material).
//
//   DAI_SHADER_DIR=shaders ./build/test_glow
//
//   [1] the emissive map is brightest along the outline and says how strong it is
//   [2] the lamps follow the glow: no glow, no light; twice the glow, twice the light
//   [3] with a rim, glass glows where it turns away from the eye and not in the middle
//   [4] what glows is mirrored by calm water, the glass around it included

#include "dai_glow.h"
#include "stage.hpp"

using namespace stage;

namespace {

const dai_vec2 SQUARE[4] = { { -0.4f, -0.4f }, { 0.4f, -0.4f }, { 0.4f, 0.4f }, { -0.4f, 0.4f } };
const uint32_t SIZE = 64;

void check_map() {
    const dai_glow_look look{ { 0, 0.1f, 0.4f }, { 0, 0.8f, 0.8f }, 0.03f, 0 };
    std::vector<uint8_t> px((size_t)SIZE * SIZE * 4);
    const float strength = dai_glow_map(SQUARE, 4, 1, &look, SIZE, px.data());
    const uint8_t *middle = &px[(SIZE / 2 * SIZE + SIZE / 2) * 4], *edge = &px[(SIZE / 2 * SIZE + SIZE / 10) * 4];
    CHECK(strength > 0.4f && strength < 2, "strength %f", strength);
    CHECK(edge[1] > middle[1] + 40 && edge[2] > middle[2], "edge %d %d, middle %d %d", edge[1], edge[2], middle[1], middle[2]);
    CHECK(middle[0] == 0 && middle[3] == 255, "middle red %d alpha %d", middle[0], middle[3]);
    CHECK(dai_glow_map(SQUARE, 2, 1, &look, SIZE, px.data()) == 0, "a line has no inside");
    CHECK(dai_glow_map(SQUARE, 4, 0, &look, SIZE, px.data()) == 0, "a map of no size");
}

dai_glow_plate plate(float glow) {
    dai_glow_plate p = {};
    p.front = { 0, 0, 1 };
    p.right = { 1, 0, 0 };
    p.depth = 0.2f;
    p.size = 1;
    p.color = { 0, 0.5f, 1 };
    p.glow = glow;
    p.back_boost = 3;
    p.range = 20;
    return p;
}

void check_lamps() {
    dai_light off[2], one[2], two[2];
    const dai_glow_plate p0 = plate(0), p1 = plate(1), p2 = plate(2);
    dai_glow_lamps(&p0, off);
    dai_glow_lamps(&p1, one);
    dai_glow_lamps(&p2, two);
    CHECK(off[0].intensity == 0 && off[1].intensity == 0, "a dark plate shines");
    CHECK(std::fabs(two[0].intensity - 2 * one[0].intensity) < 1e-5f, "%f, %f", one[0].intensity, two[0].intensity);
    CHECK(std::fabs(one[1].intensity - 3 * one[0].intensity) < 1e-5f, "back %f, front %f", one[1].intensity, one[0].intensity);
    CHECK(one[0].position.z > 0.1f && one[1].position.z < -0.1f, "lamps inside the plate");
    CHECK(one[0].direction.z > 0 && one[1].direction.z < 0, "lamps shine inwards");
    CHECK(one[0].unmirrored && one[1].unmirrored, "the lamps show beside the plate they stand for");
}

dai_material glowing_glass(dai_renderer *r, float rim) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color = { 0, 0, 0 };
    d.transparency = 0.999f;
    d.roughness = 0.05f;
    d.emissive = { 0, 0.5f, 0 };
    d.emissive_rim = rim;
    return dai_render_material_create(r, &d);
}

void check_rim(Stage &s) {
    s.effects("");
    s.look({ 0, 0, 4 }, { 0, 0, 0 });
    s.add(DAI_MESH_SPHERE, { 0, 0, 0 }, { 1, 1, 1 }, { 1, 1, 1 }, glowing_glass(s.r, 0));
    const Picture even = s.draw(1);
    s.things.back().material = glowing_glass(s.r, 1);
    const Picture rim = s.draw(1);
    s.things.clear();
    // the ball is about 34 pixels wide on each side of the middle
    const uint32_t beside = WIDTH / 2 + 31;
    CHECK(even.middle().g > 100, "no glow without a rim: %f", even.middle().g);
    CHECK(rim.middle().g < 0.3 * even.middle().g, "middle %f of %f", rim.middle().g, even.middle().g);
    CHECK(rim.at(beside, HEIGHT / 2).g > 2 * rim.middle().g, "rim %f, middle %f", rim.at(beside, HEIGHT / 2).g, rim.middle().g);
}

void check_mirrored(Stage &s) {
    s.effects("");
    dai_water_desc w = {};
    w.min_x = w.min_z = -50; w.max_x = w.max_z = 50;
    dai_render_water(s.r, &w);
    s.look({ 0, 1, 8 }, { 0, 0, 0 });
    const Picture empty = s.draw(1);
    s.add(DAI_MESH_BOX, { 0, 1.5f, 0 }, { 1, 1, 0.1f }, { 1, 1, 1 }, glowing_glass(s.r, 0));
    const Picture lit = s.draw(1);
    s.things.clear();
    dai_render_water(s.r, nullptr);
    double most = 0;
    for (uint32_t y = HEIGHT * 55 / 100; y < HEIGHT; ++y) most = std::max(most, lit.at(WIDTH / 2, y).g - empty.at(WIDTH / 2, y).g);
    CHECK(most > 20, "the water does not show the glass: %f", most);
}

} // namespace

int main() {
    check_map();
    check_lamps();
    Stage s;
    if (!s.open()) return 1;
    check_rim(s);
    check_mirrored(s);
    dai_render_destroy(s.r);
    return finish("test_glow");
}
