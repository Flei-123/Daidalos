// Daidalos - lamps with a surface (shaders/include/area_lamps.glsl).
//
//   DAI_SHADER_DIR=shaders ./build/test_area_lamps
//
//   [1] far away it lights like a point lamp, to its back not at all
//   [2] a smooth surface shows the rectangle, a rough one a wide shine; that can
//       be switched off
//   [3] the shadow's edge gets softer with the distance to what throws it, with
//       and without rays
//   [4] what stands in front of the lamp hides it in a mirror
//   [5] on a rough floor, partly hidden, it looks like a glowing board that rays find

#include "stage.hpp"

using namespace stage;

namespace {

const dai_vec3 WHITE{ 1, 1, 1 }, GREY{ 0.5f, 0.5f, 0.5f }, DOWN{ 0, -1, 0 }, ALONG{ 1, 0, 0 };
const char *const BY_RAYS = "reflections=on spot_shadows=on", *const BY_MAP = "reflections=off spot_shadows=on";

void floor_only(Stage *s, dai_material material, dai_vec3 color) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, -0.1f, 0 }, { 8, 0.1f, 8 }, color, material);
    s->look({ 0, 4, 0.01f }, { 0, 0, 0 }, 60);
}

void check_light(Stage *s) {
    std::printf("[1] light\n");
    floor_only(s, s->material(1, 0), GREY);
    s->effects("reflections=off spot_shadows=off");
    s->lamps = { dai_light_point({ 0, 5, 0 }, WHITE, 8, 60) };
    const double point = s->draw(1).middle().sum();
    s->lamps = { dai_light_area({ 0, 5, 0 }, DOWN, ALONG, 0.3f, 0.3f, WHITE, 8, 60) };
    const double area = s->draw(1).middle().sum();
    CHECK(point > 90 && std::fabs(area - point) < 0.03 * point, "a small far area lamp gives %.0f, a point %.0f", area, point);
    s->lamps[0].direction = { 0, 1, 0 };
    CHECK(s->draw(1).middle().sum() < 1, "it shines to its back");
}

int bright_pixels(const Picture &p, double least) {
    int n = 0;
    for (uint32_t y = 0; y < HEIGHT; ++y)
        for (uint32_t x = 0; x < WIDTH; ++x) n += p.at(x, y).sum() > least;
    return n;
}

void check_shine(Stage *s) {
    std::printf("[2] shine\n");
    for (const char *way : { BY_RAYS, BY_MAP }) {
        s->effects(way);
        // seen from below the lamp in a black mirror as far away again
        floor_only(s, s->material(0.03f, 1), WHITE);
        s->look({ 0, 3, 3 }, { 0, 0, 0 }, 60);
        s->lamps = { dai_light_area({ 0, 3, -3 }, { 0, -1, 1 }, ALONG, 2, 1, WHITE, 2, 60) };
        const Picture smooth = s->draw(4);
        CHECK(smooth.middle().sum() > 300, "%s: the lamp is not in the mirror (%.0f)", way, smooth.middle().sum());
        const int lamp = bright_pixels(smooth, 200);
        // 2 x 1 metres at 8.5 metres, 96 pixels per 60 degrees
        CHECK(lamp > 120 && lamp < 260, "%s: the lamp covers %d pixels, expected about 190", way, lamp);
        s->things[0].material = s->material(0.5f, 1);
        CHECK(bright_pixels(s->draw(), 30) > 4 * lamp, "%s: a rough floor does not spread the shine", way);
        s->things[0].material = s->material(0.03f, 1);
        s->lamps[0].unmirrored = 1;
        CHECK(s->draw(4).middle().sum() < 10, "%s: the lamp shows although it is not to be reflected", way);
    }
}

// Width of the edge of the shadow of a board `height` metres over the floor.
double shadow_edge(Stage *s, float height) {
    floor_only(s, s->material(1, 0), GREY);
    s->add(DAI_MESH_BOX, { 4, height, 0 }, { 4, 0.02f, 4 }, GREY);
    s->things[1].flags = 0;
    s->look({ -3, 2.5f, 0 }, { 0, 0, 0 }, 40);
    s->lamps = { dai_light_area({ 0, 4, 0 }, DOWN, ALONG, 1.2f, 1.2f, WHITE, 6, 60) };
    const Picture p = s->draw();
    std::vector<double> line;       // from the camera's feet away from it, over the edge at x = 0
    for (uint32_t y = HEIGHT / 4; y < HEIGHT * 3 / 4; ++y) {
        double sum = 0;
        for (uint32_t x = WIDTH / 2 - 8; x < WIDTH / 2 + 8; ++x) sum += p.at(x, y).sum();
        line.push_back(sum);
    }
    return edge_width(line);
}

void check_shadow(Stage *s) {
    std::printf("[3] shadow\n");
    for (const char *way : { BY_RAYS, BY_MAP }) {
        s->effects(way);
        const double low = shadow_edge(s, 0.1f), high = shadow_edge(s, 1.2f);
        CHECK(low <= 4, "%s: right over the floor the edge is %.0f pixels wide", way, low);
        CHECK(high >= low + 4, "%s: the edge does not get softer: %.0f, %.0f pixels", way, low, high);
    }
}

void check_hidden(Stage *s) {
    std::printf("[4] in front of the lamp\n");
    s->effects(BY_RAYS);
    floor_only(s, s->material(0.03f, 1), WHITE);
    s->look({ 0, 3, 3 }, { 0, 0, 0 }, 60);
    s->lamps = { dai_light_area({ 0, 3, -3 }, { 0, -1, 1 }, ALONG, 2, 1, WHITE, 2, 60) };
    s->add(DAI_MESH_SPHERE, { 0, 1.5f, -1.5f }, { 0.2f, 0.2f, 0.2f }, { 0, 0, 0 }, s->material(1, 0));
    const Picture p = s->draw(4);
    CHECK(p.middle().sum() < 40, "the ball in front of the lamp does not hide it: %.0f", p.middle().sum());
    CHECK(p.at(WIDTH / 2 + 9, HEIGHT / 2).sum() > 300, "beside the ball the lamp is gone too");
}

// Brightness down the middle of a rough floor that mirrors something bright over a black wall.
std::vector<double> shine_down_the_floor(Stage *s, bool as_lamp) {
    const float width = 4, height = 2, radiance = 0.6f;
    const dai_vec3 place{ 0, 1.5f, -6 };
    floor_only(s, s->material(0.35f, 1), WHITE);
    s->look({ 0, 1.2f, 6 }, { 0, 0, 0.5f }, 40);
    s->add(DAI_MESH_BOX, { 0, 0.4f, -2 }, { 6, 0.4f, 0.02f }, { 0, 0, 0 }, s->material(1, 0));
    s->lamps.clear();
    if (as_lamp) s->lamps = { dai_light_area(place, { 0, 0, 1 }, ALONG, width, height, WHITE,
                                             radiance * width * height / 3.14159265f, 1000) };
    else s->add(DAI_MESH_BOX, place, { width / 2, height / 2, 0.001f }, { radiance, radiance, radiance }, 0, 1);
    const Picture p = s->draw(4);
    std::vector<double> line;
    for (uint32_t y = HEIGHT / 3; y < HEIGHT; ++y) {
        double sum = 0;
        for (uint32_t x = WIDTH / 2 - 8; x < WIDTH / 2 + 8; ++x) sum += p.at(x, y).sum() / 16;
        line.push_back(sum);
    }
    return line;
}

void check_half_hidden(Stage *s) {
    std::printf("[5] half hidden on a rough floor\n");
    // many rays in each picture: pictures are averaged as they look on the screen, where
    // half bright is less than half the light
    s->effects(std::string(BY_RAYS) + " reflection_rays=64");
    const std::vector<double> lamp = shine_down_the_floor(s, true), board = shine_down_the_floor(s, false);
    double most = 0, off = 0;
    size_t where = 0;
    for (size_t i = 0; i < board.size(); ++i) {
        most = std::max(most, board[i]);
        if (std::fabs(lamp[i] - board[i]) > off) { off = std::fabs(lamp[i] - board[i]); where = i; }
    }
    CHECK(most > 150, "the board does not show: %.0f", most);
    // the highlight of a lamp is a fit and not exact; rays to the wrong place are off by all of it
    CHECK(off < 0.2 * most, "%zu rows down the lamp gives %.0f, a glowing board %.0f", where, lamp[where], board[where]);
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) { std::printf("area lamps: 0 passed, 0 failed (no device)\n"); return 0; }
    check_light(&s);
    check_shine(&s);
    check_shadow(&s);
    check_hidden(&s);
    check_half_hidden(&s);
    dai_render_destroy(s.r);
    return finish("area lamps");
}
