// Daidalos - reflections by rays (shaders/include/rays.glsl).
//
//   DAI_SHADER_DIR=shaders ./build/test_rays
//
//   [1] a mirror at any slope shows what stands behind the camera, whole
//   [2] roughness blurs, and more so the further away the reflected thing is
//       and more rays per pixel or averaged pictures make it less grainy, but not brighter;
//       what grain is left has no pattern
//   [3] the reflection follows: places, colours, pictures, a bending figure
//   [4] a mirror in a mirror, and holes in what is cut out
//   [5] switched off again nothing of it is left, and an empty scene is no problem
//   [6] a card's ray units find what the walk through the tree finds
//       (tools/testrun/lanes/ray_units.sh has a driver with such units)

#include "stage.hpp"
#include "env.hpp"

#include <cstdlib>
#include <cstring>

using namespace stage;

namespace {

const dai_vec3 WHITE{ 1, 1, 1 }, RED{ 1, 0, 0 }, GREEN{ 0, 1, 0 };
const char *const ON = "reflections=on", *const OFF = "reflections=off";
const char *const NOISY = "reflections=on denoise=off";     // where the grain itself is looked at

bool red(const Rgb &c) { return c.r > 120 && c.g < 60 && c.b < 60; }
bool green(const Rgb &c) { return c.g > 120 && c.r < 60 && c.b < 60; }

// The camera looks along -z at a mirror that leans back by `lean`; the target
// stands where the mirrored line of sight goes.
void mirror_and_target(Stage *s, dai_material mirror, float lean, float distance, dai_vec3 color) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 1, 1, 0.02f }, WHITE, mirror).rotation = turn_x(-lean);
    const float up = std::sin(2 * lean), back = std::cos(2 * lean);
    s->add(DAI_MESH_BOX, { 0, up * distance, back * distance }, { 0.4f, 0.4f, 0.4f }, color, 0, 1);
    s->look({ 0, 0, 2 }, { 0, 0, 0 });
}

void check_slopes(Stage *s) {
    std::printf("[1] slopes\n");
    const dai_material mirror = s->material(0.03f, 1);
    for (float lean : { 0.0f, 0.3f, 0.6f, 0.785f, 1.0f }) {
        mirror_and_target(s, mirror, lean, 4, RED);
        s->effects(ON);
        const Picture on = s->draw(2);
        CHECK(red(on.middle()), "leaning %.1f shows %.0f %.0f %.0f", lean, on.middle().r, on.middle().g, on.middle().b);
        int holes = 0;
        for (uint32_t y = HEIGHT / 2 - 2; y <= HEIGHT / 2 + 2; ++y)
            for (uint32_t x = WIDTH / 2 - 2; x <= WIDTH / 2 + 2; ++x) holes += !red(on.at(x, y));
        CHECK(holes == 0, "leaning %.1f: %d holes", lean, holes);
        s->effects(OFF);
        CHECK(!red(s->draw(1).middle()), "leaning %.1f reflects without the effect", lean);
    }
}

// A red wall behind the camera covers the left half of what the mirror shows.
double blur_of(Stage *s, float roughness, float distance) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 1.5f, 1.5f, 0.02f }, WHITE, s->material(roughness, 1));
    s->add(DAI_MESH_BOX, { 20, 0, distance }, { 20, 20, 0.1f }, RED, 0, 1);
    s->look({ 0, 0, 2 }, { 0, 0, 0 }, 50);
    s->effects(ON);
    const Picture p = s->draw();
    std::vector<double> line(WIDTH, 0.0);
    for (uint32_t y = HEIGHT / 2 - 10; y < HEIGHT / 2 + 10; ++y)
        for (uint32_t x = 0; x < WIDTH; ++x) line[x] += p.at(x, y).r;
    return edge_width(std::vector<double>(line.begin() + 16, line.end() - 16));
}

void check_blur(Stage *s) {
    std::printf("[2] roughness and distance\n");
    const double smooth = blur_of(s, 0.03f, 4), satin = blur_of(s, 0.25f, 4), rough = blur_of(s, 0.45f, 4);
    CHECK(smooth <= 2, "a mirror blurs over %.0f pixels", smooth);
    CHECK(satin > smooth + 3 && rough > satin + 3, "edges of %.0f, %.0f, %.0f pixels", smooth, satin, rough);
    const double near = blur_of(s, 0.25f, 0.4f);
    CHECK(near < satin * 0.7, "near the mirror the edge is %.0f pixels wide, far off %.0f", near, satin);
}

dai_texture plain_picture(dai_renderer *r, uint8_t red, uint8_t green, uint8_t alpha = 255) {
    std::vector<uint8_t> px(8 * 8 * 4);
    for (size_t i = 0; i < px.size(); i += 4) { px[i] = red; px[i + 1] = green; px[i + 2] = 0; px[i + 3] = alpha; }
    return dai_render_texture_create(r, px.data(), 8, 8, DAI_TEXTURE_COLOR_MAP);
}

// Every other square is a hole.
dai_texture checker(dai_renderer *r) {
    const uint32_t side = 32;
    std::vector<uint8_t> px((size_t)side * side * 4, 255);
    for (uint32_t i = 0; i < side * side; ++i) px[(size_t)i * 4 + 3] = (i % side / 8 + i / side / 8) % 2 ? 255 : 0;
    return dai_render_texture_create(r, px.data(), side, side, DAI_TEXTURE_COLOR_MAP);
}

// In the middle half of the rays meet the red wall.
void rough_mirror(Stage *s, const char *effects) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 1.5f, 1.5f, 0.02f }, WHITE, s->material(0.5f, 1));
    s->add(DAI_MESH_BOX, { 20, 0, 3 }, { 20, 20, 0.1f }, RED, 0, 1);
    s->look({ 0, 0, 2 }, { 0, 0, 0 }, 50);
    s->effects(effects);
}

// How uneven neighbours are.
double grain_of_middle(const Picture &p) {
    double sum = 0;
    for (uint32_t y = HEIGHT / 2 - 20; y < HEIGHT / 2 + 20; ++y)
        for (uint32_t x = WIDTH / 2 - 20; x < WIDTH / 2 + 20; ++x) sum += std::fabs(p.at(x + 1, y).r - p.at(x, y).r);
    return sum / 1600;
}

double grain_of(Stage *s, const char *effects, uint32_t pictures = 1) {
    rough_mirror(s, effects);
    return grain_of_middle(s->draw(pictures));
}

void check_grain(Stage *s) {
    const double one = grain_of(s, NOISY), many = grain_of(s, "reflections=on reflection_rays=16 denoise=off");
    CHECK(many < one * 0.5, "16 rays per pixel leave %.1f of %.1f grain", many, one);
    const double averaged = grain_of(s, NOISY, 16), longer = grain_of(s, NOISY, 64);
    CHECK(averaged < one * 0.5, "16 averaged pictures leave %.1f of %.1f grain", averaged, one);
    CHECK(longer < averaged * 0.7, "64 averaged pictures leave %.1f, 16 of them %.1f", longer, averaged);
}

// What is left of the grain has no order: a pattern shows as cloth or a grid even
// when it is faint. How alike the grain is some pixels further, 1 = the same.
void check_no_weave(Stage *s) {
    rough_mirror(s, NOISY);
    const Picture few = s->draw(8), many = s->draw(128);
    const uint32_t left = WIDTH / 2 - 24, top = HEIGHT / 2 - 24, side = 40, reach = 8;
    auto grain = [&](uint32_t x, uint32_t y) { return few.at(left + x, top + y).r - many.at(left + x, top + y).r; };
    auto alike = [&](uint32_t dx, uint32_t dy) {
        double sum = 0;
        for (uint32_t y = 0; y < side; ++y)
            for (uint32_t x = 0; x < side; ++x) sum += grain(x, y) * grain(x + dx, y + dy);
        return sum;
    };
    const double same = alike(0, 0);
    double most = 0;
    for (uint32_t dy = 0; dy <= reach; ++dy)
        for (uint32_t dx = 0; dx <= reach; ++dx)
            if (dx + dy > 0) most = std::fmax(most, std::fabs(alike(dx, dy)) / same);
    CHECK(same > 0 && most < 0.25, "the grain repeats itself: %.2f", most);
}

double mean_of_middle(const Picture &p) {
    double sum = 0;
    for (uint32_t y = HEIGHT / 2 - 20; y < HEIGHT / 2 + 20; ++y)
        for (uint32_t x = WIDTH / 2 - 20; x < WIDTH / 2 + 20; ++x) sum += p.at(x, y).r / 1600;
    return sum;
}

// Display colours averaged over time would show few rays much darker than many.
void check_brightness(Stage *s) {
    rough_mirror(s, "reflections=on antialias=taa");
    const double few = mean_of_middle(s->still());
    rough_mirror(s, "reflections=on antialias=taa reflection_rays=64");
    const double many = mean_of_middle(s->still());
    CHECK(many > 60 && std::fabs(few - many) < 0.05 * many, "one ray gives %.0f, 64 give %.0f", few, many);
}

// A lamp so small that a rough mirror finds it with one ray in hundreds.
void check_sparks(Stage *s) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 3, 3, 0.02f }, WHITE, s->material(0.5f, 1));
    dai_material_desc glaring = dai_material_desc_default();
    glaring.emissive = { 400, 400, 400 };
    s->add(DAI_MESH_SPHERE, { 0, 0, 4 }, { 0.05f, 0.05f, 0.05f }, WHITE, dai_render_material_create(s->r, &glaring));
    s->look({ 0, 0, 2 }, { 0, 0, 0 }, 50);
    s->effects(ON);
    const Picture p = s->draw(1);
    double brightest = 0;
    for (uint32_t y = 0; y < HEIGHT; ++y)
        for (uint32_t x = 0; x < WIDTH; ++x) brightest = std::max(brightest, p.at(x, y).r);
    CHECK(brightest > 1, "no ray found the lamp");
    CHECK(brightest < 130, "a single ray leaves a dot of %.0f", brightest);
}

// A polished wall behind the camera throws a lamp's bright spot at a rough mirror:
// that has to arrive as an even glow, not as dots where a ray happened to find it.
void check_highlight_in_dull_mirror(Stage *s) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 3, 3, 0.02f }, WHITE, s->material(0.5f, 1));
    s->add(DAI_MESH_BOX, { 0, 0, 4 }, { 3, 3, 0.02f }, WHITE, s->material(0.1f, 1));
    s->lamps = { dai_light_spot({ 0, 0, 1 }, { 0, 0, 1 }, WHITE, 20, 20, 30, 40) };
    s->look({ 0, 0, 2 }, { 0, 0, 0 }, 50);
    s->effects(ON);
    const Picture p = s->draw(8);
    s->lamps.clear();
    // sharp highlights leave a mean of 13 and a grain of 0.6 of it
    const double grain = grain_of_middle(p), mean = mean_of_middle(p);
    CHECK(mean > 60 && grain < 0.35 * mean, "grain of %.1f in a glow of %.1f", grain, mean);
}

void check_follows(Stage *s) {
    std::printf("[3] changes\n");
    const dai_material mirror = s->material(0.03f, 1);
    s->effects(ON);
    mirror_and_target(s, mirror, 0.4f, 4, RED);
    CHECK(red(s->draw(1).middle()), "no target to begin with");
    s->things[1].color = GREEN;
    CHECK(green(s->draw(1).middle()), "a new colour does not show");
    s->things[1].position.x += 3;
    CHECK(s->draw(1).middle().sum() < 30, "the target left, its reflection did not");
    s->things[1].position.x -= 3;

    const dai_texture first = plain_picture(s->r, 255, 0);
    s->things[1].color = WHITE;
    s->things[1].material = s->material(1, 0, 0, first);
    CHECK(red(s->draw(1).middle()), "the target's picture does not show");
    dai_render_material_destroy(s->r, s->things[1].material);
    dai_render_texture_destroy(s->r, first);
    // takes the freed slot: the same number, other content
    s->things[1].material = s->material(1, 0, 0, plain_picture(s->r, 0, 255));
    CHECK(green(s->draw(1).middle()), "the reflection shows a picture that is gone");
}

// Copies of many pictures are smaller. A scene that has few of them again must not
// show it, or a film that starts in the middle differs from one played up to there.
void check_starts_over(Stage *s) {
    const uint32_t side = 1024, many = 40;
    std::vector<uint8_t> px((size_t)side * side * 4, 255);
    for (size_t i = 0; i < px.size(); i += 4) px[i] = px[i + 1] = px[i + 2] = (uint8_t)(i / 4 * 2654435761u >> 24);
    const dai_texture fine = dai_render_texture_create(s->r, px.data(), side, side, DAI_TEXTURE_COLOR_MAP);
    mirror_and_target(s, s->material(0.03f, 1), 0.4f, 60, WHITE);
    s->things[1].scale = { 40, 40, 40 };
    s->things[1].material = s->material(1, 0, 0, fine);
    s->effects(ON);
    const Picture before = s->draw(1);
    for (uint32_t i = 0; i < many; ++i)
        s->add(DAI_MESH_BOX, { 0, -5, 0 }, { 0.1f, 0.1f, 0.1f }, WHITE,
               s->material(1, 0, 0, plain_picture(s->r, (uint8_t)i, 0)));
    const Picture crowded = s->draw(1);
    s->things.resize(2);
    CHECK(crowded.px != before.px, "this many pictures should have made their copies smaller");
    CHECK(s->draw(1).px == before.px, "the reflection remembers what was there before");
}

// A red board whose vertices hang on one joint.
void check_figure(Stage *s) {
    dai_vertex v[4] = {};
    const float corner[4][2] = { { -0.4f, -0.4f }, { -0.4f, 0.4f }, { 0.4f, 0.4f }, { 0.4f, -0.4f } };
    for (int i = 0; i < 4; ++i) {
        v[i].position = { corner[i][0], corner[i][1], 0 };
        v[i].normal = { 0, 0, -1 };
        v[i].weights[0] = 1;
    }
    const uint32_t faces_mirror[6] = { 0, 1, 2, 0, 2, 3 };
    const dai_mesh board = dai_render_mesh_create(s->r, v, 4, faces_mirror, 6);
    mirror_and_target(s, s->material(0.03f, 1), 0, 4, RED);
    s->things[1].mesh = board;
    s->things[1].scale = WHITE;
    s->things[1].joint_count = 1;
    float pose[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    s->effects(ON);
    dai_render_joints(s->r, pose, 1);
    CHECK(red(s->draw(1).middle()), "a figure at rest does not show");
    pose[12] = 2;
    dai_render_joints(s->r, pose, 1);
    CHECK(s->draw(1).middle().sum() < 30, "the figure moved, its reflection did not");
}

void check_mirrors_and_holes(Stage *s) {
    std::printf("[4] mirrors in mirrors, holes\n");
    const dai_material mirror = s->material(0.03f, 1);
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 1, 1, 0.02f }, WHITE, mirror).rotation = turn_x(-0.785398f);
    s->add(DAI_MESH_BOX, { 0, 3, 0 }, { 1, 1, 0.02f }, WHITE, mirror).rotation = turn_x(0.785398f);
    s->add(DAI_MESH_BOX, { 0, 3, 5 }, { 1, 1, 0.1f }, GREEN, 0, 1);
    s->look({ 0, 0, 2 }, { 0, 0, 0 });
    s->effects(ON);
    CHECK(green(s->draw(1).middle()), "round two corners nothing is seen");

    mirror_and_target(s, mirror, 0.4f, 4, GREEN);
    s->add(DAI_MESH_BOX, { 0, std::sin(0.8f) * 2, std::cos(0.8f) * 2 }, { 0.3f, 0.3f, 0.3f }, WHITE,
           s->material(1, 0, 0.5f, plain_picture(s->r, 255, 0, 0)), 1);
    CHECK(green(s->draw(1).middle()), "a hole hides what is behind it");
    s->things[2].material = s->material(1, 0, 0.5f, plain_picture(s->r, 255, 0, 255));
    CHECK(red(s->draw(1).middle()), "without holes it should hide it");
}

void check_off(Stage *s, const Picture &before) {
    std::printf("[5] off and empty\n");
    mirror_and_target(s, 0, 0.4f, 4, RED);
    s->effects(OFF);
    CHECK(s->draw(1).px == before.px, "the picture without rays has changed");
    s->things.clear();
    s->effects(ON);
    CHECK(s->draw(1).middle().sum() < 3, "an empty scene shows something");
}

// Turned, stretched, mirrored and flat things, some with holes, under a lamp whose shadows
// come from rays: a wide dull mirror and a bright one show all of it.
void crowd(Stage *s) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 3, 2, 0.02f }, WHITE, s->material(0.03f, 1));
    s->add(DAI_MESH_BOX, { 0, -1.5f, 3 }, { 4, 0.05f, 4 }, WHITE, s->material(0.3f, 0.5f));
    const dai_material plain = s->material(0.8f, 0), shiny = s->material(0.1f, 1);
    const dai_material grating = s->material(1, 0, 0.5f, checker(s->r));
    for (int i = 0; i < 24; ++i) {
        const float a = 0.7f * (float)i, x = std::sin(a) * 2, z = 3 + std::cos(a) * 2, size = 0.15f + 0.01f * (float)i;
        const dai_material looks[3] = { plain, shiny, grating };
        const dai_vec3 color = { i % 2 ? 1.0f : 0.2f, i % 3 ? 0.8f : 0.1f, i % 5 ? 0.3f : 1.0f };
        s->add(i % 2 ? DAI_MESH_BOX : DAI_MESH_SPHERE, { x, -1 + 0.1f * (float)i, z },
               { size, i % 4 ? size : 0.0f, i % 7 ? size * 2 : -size }, color, looks[i % 3]).rotation = turn_x(a);
    }
    s->lamps = { dai_light_area({ 0, 3, 4 }, { 0, -1, -0.2f }, { 1, 0, 0 }, 1, 1, WHITE, 6, 30) };
    s->look({ 0.5f, 1.2f, 8 }, { 0, -0.2f, 0 }, 40);
    s->effects("reflections=on spot_shadows=on");
}

void check_units(Stage *units) {
    std::printf("[6] the card's ray units\n");
    if (!dai_render_ray_units(units->r)) { std::printf("  not compared: this card has none\n"); return; }
    set_env("DAI_RAY_UNITS", "0");
    Stage walk;
    const bool open = walk.open();
    unset_env("DAI_RAY_UNITS");
    CHECK(open && !dai_render_ray_units(walk.r), "no renderer that walks the tree itself");
    if (!open) return;
    crowd(units);
    crowd(&walk);
    const Picture a = units->draw(2), b = walk.draw(2);
    int apart = 0;
    double light = 0;
    for (size_t i = 0; i < a.px.size(); ++i) { apart += std::fabs(a.px[i] - b.px[i]) > 3; light += a.px[i]; }
    CHECK(light > 20.0 * (double)a.px.size(), "the scene is dark: %.1f", light / (double)a.px.size());
    // where a ray just grazes an edge the two may round differently
    CHECK(apart * 1000 < (int)a.px.size(), "%d of %zu values differ", apart, a.px.size());
    units->lamps.clear();
    dai_render_destroy(walk.r);
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) { std::printf("rays: 0 passed, 0 failed (no device)\n"); return 0; }
    mirror_and_target(&s, 0, 0.4f, 4, RED);
    s.effects(OFF);
    const Picture before = s.draw(1);
    check_slopes(&s);
    check_blur(&s);
    check_grain(&s);
    check_no_weave(&s);
    check_brightness(&s);
    check_sparks(&s);
    check_highlight_in_dull_mirror(&s);
    check_follows(&s);
    check_starts_over(&s);
    check_figure(&s);
    check_mirrors_and_holes(&s);
    check_off(&s, before);
    check_units(&s);
    dai_render_destroy(s.r);
    return finish("rays");
}
