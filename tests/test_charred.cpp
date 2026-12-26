// Daidalos - burnt wood (dai_material_desc.charred and embers, shaders/include/charred.glsl).
//
//   DAI_SHADER_DIR=shaders ./build/test_charred
//
//   [1] burnt wood is far darker than sound wood, and not one even black
//   [2] the alpha of the ORM map says where it is burnt
//   [3] embers glow red without any light, breathe with the time, and only that far burnt
//   [4] the blocks lie on the body, not in the world

#include "dai_weather.h"
#include "stage.hpp"

#include <algorithm>

namespace {

const float HALF = 0.4f;            // metres: the board fills the middle of the picture

dai_material burnt(dai_renderer *r, float charred, float embers, dai_texture orm = 0) {
    dai_material_desc d = dai_material_desc_default();
    d.charred = charred;
    d.embers = embers;
    d.orm_tex = orm;
    return dai_render_material_create(r, &d);
}

stage::Picture board(stage::Stage &s, dai_material material, float light, dai_vec3 at = { 0, 0, 0 }) {
    s.things.clear();
    s.add(DAI_MESH_BOX, at, { HALF, HALF, 0.02f }, { 0.5f, 0.35f, 0.2f }, material);
    s.look({ at.x, at.y, at.z + 1.6f }, at);
    dai_render_sun(s.r, { 0.3f, 0.5f, 1 }, { 1, 1, 1 }, light);
    return s.draw(1);
}

struct Tones { double mean = 0, spread = 0, red = 0, blue = 0; };

// Over a part of the picture's middle, which the board covers.
Tones tones(const stage::Picture &p, uint32_t left, uint32_t right) {
    Tones t;
    double squares = 0;
    int count = 0;
    for (uint32_t y = 28; y < 68; ++y)
        for (uint32_t x = left; x < right; ++x, ++count) {
            const stage::Rgb c = p.at(x, y);
            const double grey = c.sum() / 3;
            t.mean += grey; squares += grey * grey; t.red += c.r; t.blue += c.b;
        }
    t.mean /= count; t.red /= count; t.blue /= count;
    t.spread = std::sqrt(std::max(squares / count - t.mean * t.mean, 0.0));
    return t;
}

Tones tones(const stage::Picture &p) { return tones(p, 44, 84); }

double difference(const stage::Picture &a, const stage::Picture &b) {
    double sum = 0;
    for (size_t i = 0; i < a.px.size(); ++i) sum += std::fabs(a.px[i] - b.px[i]);
    return sum / a.px.size();
}

void test_black(stage::Stage &s) {
    std::printf("[1] black\n");
    const Tones sound = tones(board(s, burnt(s.r, 0, 0), 1)), black = tones(board(s, burnt(s.r, 0.9f, 0), 1));
    CHECK(black.mean < 0.5 * sound.mean, "burnt %.1f, sound %.1f", black.mean, sound.mean);
    CHECK(black.spread > 3 * sound.spread + 2, "no blocks to see: %.2f, sound %.2f", black.spread, sound.spread);
    const stage::Picture plain = board(s, 0, 1), unburnt = board(s, burnt(s.r, 0, 5), 1);
    CHECK(difference(plain, unburnt) == 0, "embers alone change sound wood");
}

void test_mask(stage::Stage &s) {
    std::printf("[2] mask\n");
    const uint8_t halves[8] = { 255, 255, 0, 0, 255, 255, 0, 255 };         // left sound, right burnt
    const dai_texture orm = dai_render_texture_create(s.r, halves, 2, 1, DAI_TEXTURE_DATA_MAP);
    CHECK(orm != 0, "no texture");
    const stage::Picture p = board(s, burnt(s.r, 1, 0, orm), 1);
    const Tones left = tones(p, 40, 52), right = tones(p, 76, 88);
    CHECK(std::min(left.mean, right.mean) < 0.5 * std::max(left.mean, right.mean), "both halves alike: %.1f, %.1f", left.mean, right.mean);
}

void test_embers(stage::Stage &s) {
    std::printf("[3] embers\n");
    const dai_material alight = burnt(s.r, 1, 6);
    const stage::Picture first = board(s, alight, 0), again = board(s, alight, 0);
    const Tones glow = tones(first);
    CHECK(glow.red > 8 && glow.red > 4 * glow.blue, "no red glow: %.1f, blue %.1f", glow.red, glow.blue);
    CHECK(difference(first, again) == 0, "the same moment looks different");
    const dai_weather later{ 0, 0, 1.5f };
    dai_render_weather(s.r, &later);
    CHECK(difference(first, board(s, alight, 0)) > 0.1, "they do not breathe");
    dai_render_weather(s.r, nullptr);
    CHECK(tones(board(s, burnt(s.r, 0.5f, 6), 0)).mean < 0.5, "half burnt wood glows");
}

void test_moves_along(stage::Stage &s) {
    std::printf("[4] on the body\n");
    const dai_material alight = burnt(s.r, 1, 6);
    const double moved = difference(board(s, alight, 0), board(s, alight, 0, { 3.21f, 0.77f, 1.13f }));
    CHECK(moved < 0.5, "the blocks swim over a body that moves: %.2f", moved);
}

}  // namespace

int main() {
    stage::Stage s;
    if (!s.open()) return 1;
    s.effects("tone_curve=neutral");
    test_black(s);
    test_mask(s);
    test_embers(s);
    test_moves_along(s);
    dai_render_destroy(s.r);
    std::printf("charred: %d passed, %d failed\n", stage::g_pass, stage::g_fail);
    return stage::g_fail ? 1 : 0;
}
