// A shadow has the holes its caster has (shaders/shadow_holes.frag):
//   [1] a cutout lets the sun through where its map is clear, and only there
//   [2] foliage darkens by the share it covers
//   [3] the same through projected maps, and in the light of a spot
//   [4] the pattern lies still on the ground while the camera moves
#include "stage.hpp"

#include <algorithm>

using namespace stage;

namespace {

const dai_vec3 GREY = { 0.5f, 0.5f, 0.5f };
const float CARD_AT = 2.5f;             // metres above the floor, outside the picture

dai_texture picture_of(Stage &s, int use, uint8_t (*alpha)(uint32_t x, uint32_t y)) {
    const uint32_t SIDE = 64;
    std::vector<uint8_t> px((size_t)SIDE * SIDE * 4, 255);
    for (uint32_t y = 0; y < SIDE; ++y)
        for (uint32_t x = 0; x < SIDE; ++x) px[((size_t)y * SIDE + x) * 4 + 3] = alpha(x, y);
    return dai_render_texture_create(s.r, px.data(), SIDE, SIDE, use);
}

uint8_t left_half(uint32_t x, uint32_t) { return x < 32 ? 255 : 0; }
uint8_t third(uint32_t, uint32_t) { return 85; }

// Straight down on a floor. The caster is above the eye and the light above the caster.
void set_up(Stage &s) {
    s.effects("");
    s.look({ 0, 2, 0 }, { 0, 0, -0.001f }, 60);
    dai_render_shadow_extent(s.r, 10);
    s.add(DAI_MESH_BOX, { 0, -1, 0 }, { 8, 1, 8 }, GREY);
}

struct Halves { double left, right; };

Halves halves(const Picture &p) {
    Halves h{ 0, 0 };
    for (uint32_t y = HEIGHT / 2 - 10; y < HEIGHT / 2 + 10; ++y)
        for (uint32_t i = 8; i < 28; ++i) {
            h.left += p.at(WIDTH / 2 - i, y).sum() / 400;
            h.right += p.at(WIDTH / 2 + i, y).sum() / 400;
        }
    return h;
}

Halves shaded_by(Stage &s, dai_material material) {
    s.add(DAI_MESH_PLANE, { 0, CARD_AT, 0 }, { 2, 1, 2 }, GREY, material);
    const Halves h = halves(s.draw(1));
    s.things.pop_back();
    return h;
}

void check_cutout(Stage &s, const char *light) {
    const double open = halves(s.draw(1)).left;
    dai_material_desc d = dai_material_desc_default();
    const double solid = shaded_by(s, dai_render_material_create(s.r, &d)).left;
    CHECK(solid < 0.3 * open, "%s: the solid card throws no shadow: %.1f of %.1f", light, solid, open);
    d.base_color_tex = picture_of(s, DAI_TEXTURE_COLOR_MAP, left_half);
    d.alpha_cutoff = 0.5f;
    for (const bool projected : { false, true }) {
        d.flags = projected ? DAI_MAT_TRIPLANAR : 0;
        d.triplanar_scale = 4;
        const Halves h = shaded_by(s, dai_render_material_create(s.r, &d));
        const double dark = std::min(h.left, h.right), lit = std::max(h.left, h.right);
        CHECK(dark < solid + 0.05 * open && lit > open * 0.95, "%s, projected %d: half a card leaves %.1f and %.1f, solid %.1f, open %.1f",
              light, projected, dark, lit, solid, open);
    }
}

void check_foliage(Stage &s) {
    dai_material_desc d = dai_material_desc_default();
    const double open = halves(s.draw(1)).left, solid = shaded_by(s, dai_render_material_create(s.r, &d)).left;
    d.base_color_tex = picture_of(s, DAI_TEXTURE_FOLIAGE_MAP, third);
    d.foliage = 0.5f;
    const Halves h = shaded_by(s, dai_render_material_create(s.r, &d));
    d.base_color_tex = picture_of(s, DAI_TEXTURE_FOLIAGE_MAP, left_half);
    const double between = (h.left + h.right) / 2;
    // sRGB numbers: two thirds of the light are more than two thirds of the way
    CHECK(between > solid + 0.6 * (open - solid) && between < open - 0.05 * (open - solid),
          "a third covered leaves %.1f between %.1f and %.1f", between, solid, open);
    CHECK(std::fabs(h.left - h.right) < 0.05 * open, "uneven shadow: %.1f and %.1f", h.left, h.right);
}

// The floor seen from the next pixel over is the same picture, moved by a pixel. The
// texels are made coarse, so that they show.
void check_still(Stage &s) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color_tex = picture_of(s, DAI_TEXTURE_FOLIAGE_MAP, third);
    d.foliage = 0.5f;
    s.add(DAI_MESH_PLANE, { 0, CARD_AT, 0 }, { 6, 1, 6 }, GREY, dai_render_material_create(s.r, &d));
    dai_render_shadow_extent(s.r, 300);
    const float height = 2, pixel = 2 * height * std::tan(30 * 3.14159265f / 180) / (float)HEIGHT;
    const Picture first = s.draw(1);
    double most = 0;
    for (int step = 1; step <= 12; ++step) {
        const float at = pixel * (float)step;
        s.look({ at, height, 0 }, { at, 0, -0.001f }, 60);
        const Picture moved = s.draw(1);
        for (uint32_t y = 10; y < HEIGHT - 10; ++y)
            for (uint32_t x = 20; x < WIDTH - 20; ++x)
                most = std::max(most, std::fabs(first.at(x, y).sum() - moved.at(x - (uint32_t)step, y).sum()) / 3);
    }
    s.things.pop_back();
    CHECK(most < 12, "the shadow crawls under a moving camera: %.1f of 255", most);
}

}  // namespace

int main() {
    Stage s;
    if (!s.open()) return 1;
    set_up(s);
    dai_render_sun(s.r, { 0, 1, 0 }, { 1, 1, 1 }, 2);
    std::printf("[1] cutouts in the sun\n");
    check_cutout(s, "sun");
    std::printf("[2] foliage\n");
    check_foliage(s);
    std::printf("[4] a moving camera\n");
    check_still(s);
    std::printf("[3] cutouts under a spot\n");
    s.look({ 0, 2, 0 }, { 0, 0, -0.001f }, 60);
    dai_render_sun(s.r, { 0, 1, 0 }, { 1, 1, 1 }, 0);
    s.lamps = { dai_light_spot({ 0, 6, 0 }, { 0, -1, 0 }, { 1, 1, 1 }, 60, 20, 30, 40) };
    check_cutout(s, "spot");
    dai_render_destroy(s.r);
    return finish("shadow holes");
}
