// Views of the scene on displays (dai_render_side_view, docs/SCREENS.md): they show what
// their camera sees in its colours, share one picture and leave the frame alone.
#include "stage.hpp"

#include "dai_ui.h"

#include <algorithm>

using namespace stage;

namespace {

const uint32_t VIEW_WIDTH = 64, VIEW_HEIGHT = 48;

// A display that fills the picture, beside a red ball that only another camera sees.
struct Studio {
    Stage &s;
    dai_texture display;
    dai_material material;

    explicit Studio(Stage &stage) : s(stage) {
        display = dai_render_display_create(s.r, VIEW_WIDTH, VIEW_HEIGHT, 1.0f);
        dai_material_desc d = dai_material_desc_default();
        d.base_color = { 0, 0, 0 };
        d.roughness = 1;
        d.uv_scale.y = -1;
        d.uv_offset.y = 1;
        d.name = "monitor";
        material = dai_render_material_create(s.r, &d);
        dai_render_material_show(s.r, "monitor", display);
        s.add(DAI_MESH_BOX, { 0, 0, 0 }, { 2, 1.5f, 0.1f }, { 1, 1, 1 }, material);
        s.add(DAI_MESH_SPHERE, { 50, 0, 0 }, { 1, 1, 1 }, { 1, 0, 0 }, 0, 0.8f);
        s.look({ 0, 0, 4 }, { 0, 0, 0 });
    }
    ~Studio() {
        s.things.clear();
        dai_render_texture_destroy(s.r, display);
        dai_render_material_destroy(s.r, material);
    }
    dai_side_view view() const {
        dai_side_view v = {};
        v.width = VIEW_WIDTH; v.height = VIEW_HEIGHT;
        v.scene = 1;
        v.eye = { 50, 0, 5 }; v.target = { 50, 0, 0 }; v.up = { 0, 1, 0 };
        v.fov = 40; v.nearest = 0.05f; v.farthest = 50;
        return v;
    }
    void take(const dai_side_view &v, float tube = 0) {
        const dai_screen_look look = { display, 1, tube, 0 };
        CHECK(dai_render_side_view(s.r, &v, s.things.data(), (uint32_t)s.things.size(), &look, 1) == DAI_OK, "side view: %s",
              dai_render_last_error(s.r));
    }
};

void check_shows_its_view(Stage &s) {
    s.effects("");
    Studio studio(s);
    const Rgb before = s.draw(1).middle();
    studio.take(studio.view());
    const Picture shown = s.draw(1);
    CHECK(before.sum() < 6, "an empty display shines: %f", before.sum());

    s.look({ 50, 0, 5 }, { 50, 0, 0 });
    const Rgb real = s.draw(1).middle();
    const Rgb there = shown.middle();
    CHECK(there.r > 100 && std::fabs(there.r - real.r) < 8 && std::fabs(there.g - real.g) < 8,
          "the ball is %f %f and on the display %f %f", real.r, real.g, there.r, there.g);
}

// A lens shifted to the right moves the ball to the left.
void check_shift(Stage &s) {
    Studio studio(s);
    dai_side_view v = studio.view();
    v.shift_right = 0.8f;
    studio.take(v);
    const Picture p = s.draw(1);
    const Rgb middle = p.middle(), left = p.at(WIDTH / 10, HEIGHT / 2);
    CHECK(left.r > 100 && middle.r < 0.5 * left.r, "the shifted ball is %f in the middle and %f on the left", middle.r, left.r);
}

void check_unseen(Stage &s) {
    Studio studio(s);
    s.things.back().flags |= DAI_RI_UNSEEN;
    studio.take(studio.view());
    const Rgb shown = s.draw(1).middle();
    CHECK(shown.r > 100, "a side view leaves out what only the camera must not see: %f", shown.r);
    s.look({ 50, 0, 5 }, { 50, 0, 0 });
    const Rgb straight = s.draw(1).middle();
    CHECK(straight.r < 60, "the camera sees the unseen ball: %f", straight.r);
}

void check_way_up(Stage &s) {
    Studio studio(s);
    dai_side_view v = studio.view();
    v.eye.y = v.target.y = 1;               // so the ball is in the lower half
    studio.take(v);
    const Picture p = s.draw(1);
    CHECK(p.at(WIDTH / 2, HEIGHT * 3 / 4).r > p.at(WIDTH / 2, HEIGHT / 8).r + 60, "it stands on its head");
}

void check_leaves_the_frame_alone(Stage &s) {
    Studio studio(s);
    s.things[0].material = 0;
    s.things[0].emissive = 0.3f;
    dai_render_lens_shift(s.r, 0, 0.2f);
    const Picture before = s.draw(1);
    studio.take(studio.view());
    const Picture after = s.draw(1);
    dai_render_lens_shift(s.r, 0, 0);
    CHECK(greatest_difference(before, after) < 1.5, "a side view changes the frame by %f", greatest_difference(before, after));
}

void check_wider_than_the_frame(Stage &s) {
    s.effects("");
    Studio studio(s);
    dai_side_view v = studio.view();
    v.width = VIEW_WIDTH * 4; v.height = VIEW_HEIGHT;
    const float half_height = 5 * std::tan(v.fov * 0.5f * 3.14159265f / 180);
    const float beside = half_height * 4 * VIEW_WIDTH / VIEW_HEIGHT * 0.85f;
    v.eye.x += beside; v.target.x += beside;        // the ball stands near the left edge
    studio.take(v);
    const Picture shown = s.draw(1);
    double reddest = 0;
    for (uint32_t x = 0; x < WIDTH / 2; ++x) reddest = std::max(reddest, shown.at(x, HEIGHT / 2).r);
    CHECK(reddest > 60, "what stands at the edge of a wide view is missing: %f", reddest);
}

void check_knows_what_is_hidden(Stage &s) {
    s.effects("");
    Studio studio(s);
    s.draw(3);
    CHECK(!dai_render_display_hidden(s.r, studio.display), "a screen in plain sight counts as hidden");
    s.add(DAI_MESH_BOX, { 0, 0, 1 }, { 3, 3, 0.1f }, { 1, 1, 1 });
    s.draw(3);
    CHECK(dai_render_display_hidden(s.r, studio.display), "a screen behind a wall counts as seen");
    studio.take(studio.view());
    CHECK(dai_render_display_hidden(s.r, studio.display), "a side view changes what the player sees");
    s.things.back().position.x = 3;
    s.draw(3);
    CHECK(!dai_render_display_hidden(s.r, studio.display), "half a screen beside a wall counts as hidden");
}

// A shadow map drawn anew counts as a draw call.
void check_keeps_the_shadows(Stage &s) {
    s.effects("quality=high");
    Studio studio(s);
    dai_side_view views[2] = { studio.view(), studio.view() };
    views[0].eye = { 47, 3, 5 };                 // no earlier check saw it from here, so its maps are not kept yet
    views[1].number = 1;
    views[1].eye = { 53, 3, 5 };
    uint32_t drawn[2][3] = {};
    for (uint32_t (&round)[3] : drawn) {
        for (int i = 0; i < 2; ++i) {
            studio.take(views[i]);
            round[i] = dai_render_last_draws(s.r);
        }
        s.draw(1);
        round[2] = dai_render_last_draws(s.r);
    }
    s.draw(1);
    CHECK(drawn[1][2] == dai_render_last_draws(s.r), "a side view costs the frame its shadow maps: %u draws, not %u", drawn[1][2],
          dai_render_last_draws(s.r));
    for (int i = 0; i < 2; ++i)
        CHECK(drawn[1][i] < drawn[0][i], "view %d draws its shadow maps again: %u draws after %u", i, drawn[1][i], drawn[0][i]);
}

void check_alone(Stage &s) {
    Studio studio(s);
    dai_side_view v = studio.view();
    v.alone = 1;
    v.background = { 0, 0.5f, 0 };
    v.eye.x = v.target.x = 80;              // nothing there
    studio.take(v);
    const Rgb c = s.draw(1).middle();
    CHECK(c.g > 60 && c.r < 10 && c.b < 10, "the background is %f %f %f", c.r, c.g, c.b);
}

// Half the picture white: laid over the view, in its pixels, and not over the frame.
void check_interface(Stage &s) {
    Studio studio(s);
    dai_side_view v = studio.view();
    v.scene = 0;
    v.background = { 0, 0, 0.5f };
    const float right = VIEW_WIDTH / 2, bottom = VIEW_HEIGHT;
    const float corners[6][2] = { { 0, 0 }, { right, 0 }, { right, bottom }, { 0, 0 }, { right, bottom }, { 0, bottom } };
    dai_ui_vertex quad[6] = {};
    for (int i = 0; i < 6; ++i) { quad[i].x = corners[i][0]; quad[i].y = corners[i][1]; quad[i].color = 0xFFFFFFFFu; }
    const uint32_t count = 6;
    const dai_texture none = 0;
    dai_render_ui(s.r, quad, 6, &count, &none, 1);
    studio.take(v);
    const Picture p = s.draw(1);
    const Rgb left = p.at(WIDTH / 4, HEIGHT / 2), other = p.at(WIDTH * 3 / 4, HEIGHT / 2);
    CHECK(left.r > 200 && left.b > 200, "its left half is %f %f %f", left.r, left.g, left.b);
    CHECK(other.b > 60 && other.r < 10, "its right half is %f %f %f", other.r, other.g, other.b);
}

void check_tube(Stage &s) {
    Studio studio(s);
    studio.take(studio.view());
    const Picture plain = s.draw(1);
    studio.take(studio.view(), 1);
    const Picture tube = s.draw(1);
    CHECK(greatest_difference(plain, tube) > 20, "a tube looks like a flat screen");
    CHECK(tube.middle().r > 0.4 * plain.middle().r && tube.middle().r > 2 * tube.middle().g, "a tube shows %f %f, not %f %f",
          tube.middle().r, tube.middle().g, plain.middle().r, plain.middle().g);
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) return finish("test_screens");
    check_shows_its_view(s);
    check_shift(s);
    check_unseen(s);
    check_way_up(s);
    check_leaves_the_frame_alone(s);
    check_wider_than_the_frame(s);
    check_knows_what_is_hidden(s);
    check_keeps_the_shadows(s);
    check_alone(s);
    check_interface(s);
    check_tube(s);
    dai_render_destroy(s.r);
    return finish("test_screens");
}
