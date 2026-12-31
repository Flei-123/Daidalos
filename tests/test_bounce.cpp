// Daidalos - light bounced live (dai_effects.bounce).
//
//   DAI_SHADER_DIR=shaders ./build/test_bounce
//
//   [1] the setting is understood and follows the quality level
//   [2] a red wall colours the floor beside it, and off is the picture as before
//   [3] a lamp switched off takes its bounced light along within a few pictures
//   [4] a moved lamp takes the light with it
//   [5] a solid wall lets nothing through
//   [6] a still picture does not depend on what was drawn before it
//   [7] a paused world does not flicker, and is shown again without being drawn
//
// With a folder as argument the pictures of [2] are written there as PPM.

#include "dai_effects.h"
#include "dai_render.h"
#include "dai_ui.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 160, HEIGHT = 90;
const int PICTURES_TO_FOLLOW = 30;      // "within a few pictures": half a second, a bounce a picture

typedef std::vector<uint8_t> Picture;   // RGBA
struct Rect { uint32_t x, y, w, h; };

const Rect FLOOR_LEFT = { 34, 66, 12, 6 };      // beside the red wall
const Rect FLOOR_RIGHT = { 114, 66, 12, 6 };    // beside the white one
const Rect WHOLE = { 0, 0, WIDTH, HEIGHT };

struct Room {
    std::vector<dai_render_instance> parts;
    dai_light lamp = {};
    bool lit = true;

    void add(dai_vec3 at, dai_vec3 half, dai_vec3 color, dai_material material) {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = DAI_MESH_BOX;
        in.position = at;
        in.scale = half;
        in.color = color;
        in.material = material;
        parts.push_back(in);
    }
};

// A closed room of 6 x 3 x 6 m with a red left wall, seen from inside its front.
Room closed_room(dai_material matt) {
    const dai_vec3 white = { 0.8f, 0.8f, 0.8f }, red = { 0.85f, 0.04f, 0.03f };
    Room room;
    room.add({ 0, -0.2f, 0 }, { 3.4f, 0.2f, 3.4f }, white, matt);
    room.add({ 0, 3.2f, 0 }, { 3.4f, 0.2f, 3.4f }, white, matt);
    room.add({ -3.2f, 1.5f, 0 }, { 0.2f, 1.5f, 3.4f }, red, matt);
    room.add({ 3.2f, 1.5f, 0 }, { 0.2f, 1.5f, 3.4f }, white, matt);
    room.add({ 0, 1.5f, -3.2f }, { 3.4f, 1.5f, 0.2f }, white, matt);
    room.add({ 0, 1.5f, 3.2f }, { 3.4f, 1.5f, 0.2f }, white, matt);
    room.lamp = dai_light_point({ 0, 2.3f, 0 }, { 1, 1, 1 }, 3.0f, 9.0f);
    room.lamp.shadow = 1;
    return room;
}

dai_renderer *create_renderer() {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.shadow_size = 512;
    desc.msaa = 1;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) std::printf("renderer: %s\n", err);
    return r;
}

void set_effects(dai_renderer *r, const char *text) {
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    char err[128] = { 0 };
    CHECK(dai_effects_parse(text, &fx, &quality, err, sizeof(err)), "%s", err);
    dai_render_quality(r, quality);
    dai_render_effects(r, &fx);
}

void set_scene(dai_renderer *r, const Room &room) {
    dai_render_camera(r, { 0, 1.6f, 2.8f }, { 0, 0.9f, -1.0f }, { 0, 1, 0 }, 65.0f, 0.1f, 50.0f);
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0.0f);
    dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0.0f);
    dai_render_lights(r, &room.lamp, room.lit ? 1 : 0);
}

Picture draw(dai_renderer *r, const Room &room, bool still) {
    set_scene(r, room);
    const auto render = still ? dai_render_still : dai_render_frame;
    CHECK(render(r, room.parts.data(), (uint32_t)room.parts.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture px((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

Picture follow(dai_renderer *r, const Room &room) {
    Picture px;
    for (int i = 0; i < PICTURES_TO_FOLLOW; ++i) px = draw(r, room, false);
    return px;
}

double mean(const Picture &px, const Rect &at, int channel) {
    double sum = 0;
    for (uint32_t y = at.y; y < at.y + at.h; ++y)
        for (uint32_t x = at.x; x < at.x + at.w; ++x) sum += px[(y * WIDTH + x) * 4 + channel];
    return sum / (at.w * at.h);
}

double brightness(const Picture &px, const Rect &at) {
    return (mean(px, at, 0) + mean(px, at, 1) + mean(px, at, 2)) / 3.0;
}

double redness(const Picture &px, const Rect &at) { return mean(px, at, 0) / std::fmax(mean(px, at, 1), 1.0); }

void save(const std::string &folder, const char *name, const Picture &px) {
    if (folder.empty()) return;
    FILE *f = std::fopen((folder + "/" + name + ".ppm").c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%u %u\n255\n", WIDTH, HEIGHT);
    for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
    std::fclose(f);
}

void test_setting() {
    std::printf("[1] the setting\n");
    dai_effects fx = {};
    int quality = DAI_QUALITY_MEDIUM;
    CHECK(dai_effects_parse("bounce=high", &fx, &quality, nullptr, 0), "bounce=high");
    CHECK(fx.bounce == DAI_BOUNCE_HIGH && fx.enabled, "bounce=high switches effects on");
    CHECK(!dai_effects_parse("bounce=ultra", &fx, &quality, nullptr, 0), "unknown level");
    const dai_effects on = dai_effects{ 1 };
    CHECK(dai_effects_resolve(&on, DAI_QUALITY_MEDIUM).bounce == DAI_BOUNCE_OFF, "medium");
    CHECK(dai_effects_resolve(&on, DAI_QUALITY_HIGH).bounce == DAI_BOUNCE_MEDIUM, "high");
    CHECK(dai_effects_resolve(&on, DAI_QUALITY_ULTRA).bounce == DAI_BOUNCE_HIGH, "ultra");
    CHECK(dai_effects_resolve(nullptr, DAI_QUALITY_ULTRA).bounce == DAI_BOUNCE_OFF, "no effects");
}

const char *const OFF = "quality=high antialias=off bounce=off";
const char *const ON = "quality=high antialias=off bounce=high";

void test_colour(dai_renderer *r, const Room &room, const std::string &folder) {
    std::printf("[2] colour from a wall\n");
    set_effects(r, OFF);
    const Picture before = draw(r, room, true);
    set_effects(r, ON);
    const Picture bounced = draw(r, room, true);
    set_effects(r, OFF);
    const Picture after = draw(r, room, true);
    save(folder, "bounce_off", before);
    save(folder, "bounce_on", bounced);
    CHECK(before == after, "off after on is not the picture from before");
    CHECK(brightness(bounced, FLOOR_LEFT) > brightness(before, FLOOR_LEFT) + 2.0, "no light arrives: %.1f -> %.1f",
          brightness(before, FLOOR_LEFT), brightness(bounced, FLOOR_LEFT));
    CHECK(redness(bounced, FLOOR_LEFT) > redness(before, FLOOR_LEFT) * 1.05, "no red beside the red wall: %.3f -> %.3f",
          redness(before, FLOOR_LEFT), redness(bounced, FLOOR_LEFT));
    CHECK(redness(bounced, FLOOR_LEFT) > redness(bounced, FLOOR_RIGHT) * 1.05, "as red far from the wall: %.3f / %.3f",
          redness(bounced, FLOOR_LEFT), redness(bounced, FLOOR_RIGHT));
}

void test_lamp(dai_renderer *r, Room room) {
    set_effects(r, ON);
    const Picture lit = follow(r, room);
    std::printf("[3] lamp off\n");
    room.lit = false;
    const Picture dark = follow(r, room);
    std::printf("    lit %.1f, lamp off %.1f\n", brightness(lit, WHOLE), brightness(dark, WHOLE));
    CHECK(brightness(lit, WHOLE) > 30.0, "lit room: %.1f", brightness(lit, WHOLE));
    CHECK(brightness(dark, WHOLE) < brightness(lit, WHOLE) * 0.05, "light stays after the lamp: %.1f", brightness(dark, WHOLE));

    std::printf("[4] moved lamp\n");
    room.lit = true;
    room.lamp.position = { -2.2f, 1.2f, -1.0f };
    const Picture left = follow(r, room);
    room.lamp.position = { 2.2f, 1.2f, -1.0f };
    const Picture right = follow(r, room);
    CHECK(redness(left, FLOOR_RIGHT) > redness(right, FLOOR_RIGHT) * 1.05,
          "the red light does not leave with the lamp: %.3f / %.3f", redness(left, FLOOR_RIGHT), redness(right, FLOOR_RIGHT));
}

// The suggestion for a machine; only a software renderer is certain in a test.
void test_auto(dai_renderer *r, const Room &room) {
    if (!std::strstr(dai_render_device_name(r), "llvmpipe")) return;
    std::printf("[2b] auto without a graphics card\n");
    set_effects(r, OFF);
    const Picture off = draw(r, room, true);
    set_effects(r, "quality=high antialias=off");
    CHECK(draw(r, room, true) == off, "auto bounces light in software");
}

// The camera's half and the lamp's half are separate rooms.
void test_wall(dai_renderer *r, Room room, dai_material matt) {
    std::printf("[5] solid wall\n");
    room.add({ 0, 1.5f, 0 }, { 3.2f, 1.5f, 0.15f }, { 0.8f, 0.8f, 0.8f }, matt);
    room.lamp.position = { 0, 2.0f, -1.6f };
    set_effects(r, ON);
    const Picture behind = draw(r, room, true);
    CHECK(brightness(behind, WHOLE) < 3.0, "light leaks through: %.2f", brightness(behind, WHOLE));
}

void test_still(dai_renderer *r, const Room &room) {
    std::printf("[6] still pictures\n");
    set_effects(r, ON);
    const Picture first = draw(r, room, true);
    Room other = room;
    other.lamp.position = { 2.0f, 1.0f, 1.0f };
    follow(r, other);
    CHECK(draw(r, room, true) == first, "the picture depends on what came before");
}

void test_held(dai_renderer *r, const Room &room) {
    std::printf("[7] a paused world\n");
    set_effects(r, ON);
    follow(r, room);
    dai_render_hold_light(r, 1);
    const Picture first = draw(r, room, false);
    for (int i = 0; i < 4; ++i) CHECK(draw(r, room, false) == first, "held light flickers in picture %d", i + 1);
    dai_render_hold_light(r, 0);
}

Picture picture_of(dai_renderer *r) {
    Picture px((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

void put_bar(dai_renderer *r) {
    const uint32_t green = 0xff00ff00u, count = 6, texture = 0;
    const float right = 40, bottom = 12;
    const dai_ui_vertex bar[count] = { { 0, 0, 0, 0, green },     { right, 0, 0, 0, green },      { right, bottom, 0, 0, green },
                                       { 0, 0, 0, 0, green },     { right, bottom, 0, 0, green }, { 0, bottom, 0, 0, green } };
    dai_render_ui(r, bar, count, &count, &texture, 1);
}

void test_kept(dai_renderer *r, const Room &room, const char *effects) {
    std::printf("[7b] shown again: %s\n", effects);
    set_effects(r, effects);
    follow(r, room);
    CHECK(dai_render_kept_frame(r) == DAI_ERR_STATE, "a running world was kept");
    dai_render_hold_light(r, 1);
    draw(r, room, false);
    const Picture whole = draw(r, room, false);
    for (int i = 0; i < 4; ++i) {
        CHECK(dai_render_kept_frame(r) == DAI_OK, "kept: %s", dai_render_last_error(r));
        CHECK(picture_of(r) == whole, "showing it again changes picture %d", i + 1);
    }
    put_bar(r);
    CHECK(dai_render_kept_frame(r) == DAI_OK, "kept with a menu: %s", dai_render_last_error(r));
    const Picture menu = picture_of(r);
    const Rect bar = { 4, 2, 30, 8 }, rest = { 0, 20, WIDTH, HEIGHT - 20 };
    CHECK(mean(menu, bar, 1) > 200 && mean(menu, bar, 0) < 60, "no menu over the picture: %.0f", mean(menu, bar, 1));
    CHECK(brightness(menu, rest) == brightness(whole, rest), "the menu changes the world below it");
    dai_render_ui(r, nullptr, 0, nullptr, nullptr, 0);
    dai_render_resize(r, WIDTH + 32, HEIGHT);
    CHECK(dai_render_kept_frame(r) == DAI_ERR_STATE, "a picture of another size was shown");
    dai_render_resize(r, WIDTH, HEIGHT);
    dai_render_hold_light(r, 0);
}

} // namespace

int main(int argc, char **argv) {
    test_setting();
    dai_renderer *r = create_renderer();
    if (!r) return 1;
    dai_material_desc d = dai_material_desc_default();
    d.roughness = 0.95f;
    const dai_material matt = dai_render_material_create(r, &d);
    const Room room = closed_room(matt);
    test_colour(r, room, argc > 1 ? argv[1] : "");
    test_auto(r, room);
    test_lamp(r, room);
    test_wall(r, room, matt);
    test_still(r, room);
    test_held(r, room);
    for (const char *smoothing : { "off", "fxaa", "taa" })
        test_kept(r, room, (std::string("quality=high bounce=high antialias=") + smoothing).c_str());
    dai_render_destroy(r);
    std::printf("%s: %d checks, %d failures\n", g_fail ? "FAIL" : "ok", g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
