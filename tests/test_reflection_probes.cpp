// Daidalos - what smooth surfaces reflect (include/dai_reflection_probes.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_reflection_probes
//
//   [1] a mirror shows the wall it is turned to, on all six sides
//   [2] it shows the part of the wall that is there, not the one straight
//       across from where the picture was taken
//   [3] a rough one mixes the walls
//   [4] outside the box nothing changes, and neither does the host's own view
//   [5] of two boxes the smaller one counts
//   [6] a changed list keeps the pictures of the boxes that stayed
//   [7] taking the probes away gives the first picture again, to the byte
//   [8] the same pictures when they are drawn into the corner of a larger frame
//   [10] taking a box keeps the host's sample count

#include "dai_reflection_probes.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 96, HEIGHT = 64;
const float ROOM = 4;           // metres from the middle to a wall
const float QUARTER = 1.5707963f;

typedef std::vector<uint8_t> Picture;   // RGBA

const dai_vec3 RED{ 1, 0, 0 }, GREEN{ 0, 1, 0 }, BLUE{ 0, 0, 1 }, YELLOW{ 1, 1, 0 }, CYAN{ 0, 1, 1 }, VIOLET{ 1, 0, 1 };

struct Look { float r, g, b; };

bool looks_like(const Look &l, const dai_vec3 &c) {
    const float limit = 90;
    return (l.r > limit) == (c.x > 0) && (l.g > limit) == (c.y > 0) && (l.b > limit) == (c.z > 0);
}

dai_quat turn(float x, float y, float z, float angle) {
    const float s = std::sin(angle / 2);
    return dai_quat{ x * s, y * s, z * s, std::cos(angle / 2) };
}

struct Room {
    dai_renderer *r = nullptr;
    dai_material smooth = 0, rough = 0;
    std::vector<dai_render_instance> walls;

    // A wall that glows in its own colour, whatever the light is.
    void wall(dai_vec3 at, dai_vec3 size, dai_vec3 color) {
        dai_render_instance w = dai_render_instance_default();
        w.mesh = DAI_MESH_BOX;
        w.position = at;
        w.scale = dai_vec3{ size.x / 2, size.y / 2, size.z / 2 };
        w.color = color;
        w.emissive = 1;
        walls.push_back(w);
    }

    dai_material metal(float roughness) {
        dai_material_desc d = dai_material_desc_default();
        d.metallic = 1;
        d.roughness = roughness;
        return dai_render_material_create(r, &d);
    }

    bool open(int msaa = 0) {
        dai_render_desc desc = {};
        desc.msaa = msaa;
        desc.width = WIDTH;
        desc.height = HEIGHT;
        desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
        char err[256] = { 0 };
        r = dai_render_create(&desc, err, sizeof(err));
        if (!r) { std::printf("renderer: %s\n", err); return false; }
        dai_render_quality(r, DAI_QUALITY_LOW);
        dai_render_sun(r, dai_vec3{ 0, 1, 0 }, dai_vec3{ 1, 1, 1 }, 0);
        dai_render_ambient(r, dai_vec3{ 1, 1, 1 }, dai_vec3{ 1, 1, 1 }, 0.05f);
        dai_render_fog(r, 0, dai_vec3{ 0, 0, 0 });
        dai_render_exposure(r, 1);
        smooth = metal(0.05f);
        rough = metal(1.0f);
        const float side = ROOM * 2, thin = 0.2f, off = ROOM + 0.1f;
        // the wall at +x has another colour from one metre behind the middle on
        wall({ off, 0, 1.5f }, { thin, side, side - 3 }, RED);
        wall({ off, 0, -2.5f }, { thin, side, 3 }, VIOLET);
        wall({ -off, 0, 0 }, { thin, side, side }, GREEN);
        wall({ 0, off, 0 }, { side, thin, side }, YELLOW);
        wall({ 0, -off, 0 }, { side, thin, side }, CYAN);
        wall({ 0, 0, off }, { side, side, thin }, BLUE);
        wall({ 0, 0, -off }, { side, side, thin }, dai_vec3{ 1, 1, 1 });
        return true;
    }

    dai_result take(const std::vector<dai_reflection_probe> &probes) {
        return dai_render_reflection_probes(r, probes.data(), (uint32_t)probes.size(), walls.data(),
                                            (uint32_t)walls.size());
    }

    // The room, seen from a metre in front of a mirror at `at`.
    Picture draw(dai_vec3 at, dai_quat rotation, dai_material material) {
        dai_render_camera(r, dai_vec3{ at.x, at.y, at.z + 1 }, at, dai_vec3{ 0, 1, 0 }, 40, 0.05f, 50);
        std::vector<dai_render_instance> all = walls;
        dai_render_instance mirror = dai_render_instance_default();
        mirror.mesh = DAI_MESH_BOX;
        mirror.position = at;
        mirror.rotation = rotation;
        mirror.scale = dai_vec3{ 0.5f, 0.5f, 0.005f };
        mirror.color = dai_vec3{ 1, 1, 1 };
        mirror.material = material;
        all.push_back(mirror);
        CHECK(dai_render_frame(r, all.data(), (uint32_t)all.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
        Picture p((size_t)WIDTH * HEIGHT * 4);
        CHECK(dai_render_readback(r, p.data(), p.size()) == DAI_OK, "the frame has the wrong size");
        return p;
    }

    Look middle(dai_vec3 at, dai_quat rotation, dai_material material) {
        const Picture p = draw(at, rotation, material);
        const uint8_t *px = &p[((size_t)HEIGHT / 2 * WIDTH + WIDTH / 2) * 4];
        return Look{ (float)px[0], (float)px[1], (float)px[2] };
    }
};

const dai_vec3 MIDDLE{ 0, 0, 0 };
const dai_reflection_probe WHOLE_ROOM{ { 0, 0, 0 }, { 0, 0, 0, 1 }, { ROOM * 2, ROOM * 2, ROOM * 2 } };

void check_look(const char *what, const Look &l, const dai_vec3 &expected) {
    CHECK(looks_like(l, expected), "%s: %.0f %.0f %.0f", what, l.r, l.g, l.b);
}

void test_sides(Room &room) {
    std::printf("[1] every side\n");
    // the camera looks along -z, so half a quarter turn shows what is beside it
    check_look("right", room.middle(MIDDLE, turn(0, 1, 0, QUARTER / 2), room.smooth), RED);
    check_look("left", room.middle(MIDDLE, turn(0, 1, 0, -QUARTER / 2), room.smooth), GREEN);
    check_look("above", room.middle(MIDDLE, turn(1, 0, 0, -QUARTER / 2), room.smooth), YELLOW);
    check_look("below", room.middle(MIDDLE, turn(1, 0, 0, QUARTER / 2), room.smooth), CYAN);
    check_look("behind the camera", room.middle(MIDDLE, turn(0, 1, 0, 0), room.smooth), BLUE);
}

void test_place(Room &room) {
    std::printf("[2] the right part of the wall\n");
    check_look("beside", room.middle({ 0, 0, -2.5f }, turn(0, 1, 0, QUARTER / 2), room.smooth), VIOLET);
    check_look("in front", room.middle({ 0, 0, 2 }, turn(0, 1, 0, QUARTER / 2), room.smooth), RED);
}

void test_roughness(Room &room) {
    std::printf("[3] roughness\n");
    const Look sharp = room.middle(MIDDLE, turn(0, 1, 0, -QUARTER / 2), room.smooth);
    const Look dull = room.middle(MIDDLE, turn(0, 1, 0, -QUARTER / 2), room.rough);
    CHECK(sharp.g - sharp.r > 150, "a mirror towards green: %.0f %.0f %.0f", sharp.r, sharp.g, sharp.b);
    CHECK(dull.r > sharp.r + 20 && dull.b > sharp.b + 20 && dull.g > dull.r, "matt metal towards green: %.0f %.0f %.0f",
          dull.r, dull.g, dull.b);
}

void test_boxes(Room &room, const Picture &before) {
    std::printf("[4] [5] boxes\n");
    const dai_reflection_probe elsewhere{ { 2, 0, 2 }, { 0, 0, 0, 1 }, { 2, 2, 2 } };
    CHECK(room.take({ elsewhere }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    CHECK(room.draw(MIDDLE, turn(0, 1, 0, 0.3f), room.smooth) == before, "a mirror outside the box has changed");

    // a narrow box finds the violet part much closer than the room does
    const dai_reflection_probe small{ { 0, 0, 0 }, { 0, 0, 0, 1 }, { 1.5f, 1.5f, 8 } };
    const dai_vec3 back{ 0, 0, -0.5f };
    CHECK(room.take({ small }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    const Look alone = room.middle(back, turn(0, 1, 0, QUARTER / 2), room.smooth);
    CHECK(room.take({ WHOLE_ROOM, small }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    const Look both = room.middle(back, turn(0, 1, 0, QUARTER / 2), room.smooth);
    check_look("small box", alone, VIOLET);
    check_look("small box in the large one", both, VIOLET);
}

dai_result begin_update(Room &room, const std::vector<dai_reflection_probe> &probes) {
    return dai_render_reflection_probes_update(room.r, probes.data(), (uint32_t)probes.size(), room.walls.data(),
                                               (uint32_t)room.walls.size());
}

// Draws what is left, and says how many steps that took.
int finish_update(Room &room) {
    int steps = 0;
    for (; dai_render_reflection_probes_pending(room.r) && steps < 100; ++steps)
        CHECK(dai_render_reflection_probes_step(room.r, room.walls.data(), (uint32_t)room.walls.size()) == DAI_OK,
              "step: %s", dai_render_last_error(room.r));
    return steps;
}

dai_result update(Room &room, const std::vector<dai_reflection_probe> &probes) {
    const dai_result result = begin_update(room, probes);
    finish_update(room);
    return result;
}

// A new box must not cost one picture: a face per step, the old pictures shown meanwhile.
void test_spread(Room &room) {
    std::printf("[9] spread over steps\n");
    const dai_reflection_probe other{ { 2, 0, 2 }, { 0, 0, 0, 1 }, { 1, 1, 1 } };
    const dai_quat right = turn(0, 1, 0, QUARTER / 2);
    CHECK(room.take({ WHOLE_ROOM }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    CHECK(begin_update(room, { WHOLE_ROOM, other }) == DAI_OK, "added: %s", dai_render_last_error(room.r));
    CHECK(dai_render_reflection_probes_pending(room.r), "a new box was taken at once");
    check_look("while pending", room.middle(MIDDLE, right, room.smooth), RED);
    const int steps = finish_update(room);
    CHECK(steps == 6, "a new box took %d steps", steps);
    CHECK(begin_update(room, { WHOLE_ROOM }) == DAI_OK, "removed: %s", dai_render_last_error(room.r));
    CHECK(!dai_render_reflection_probes_pending(room.r), "a kept box was taken again");
}

// Boxes that come and go: what stays put keeps its picture, what is new is taken.
void test_update(Room &room) {
    std::printf("[6] update\n");
    const dai_reflection_probe other{ { 2, 0, 2 }, { 0, 0, 0, 1 }, { 1, 1, 1 } };
    const dai_quat right = turn(0, 1, 0, QUARTER / 2);
    CHECK(room.take({ WHOLE_ROOM }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    const std::vector<dai_render_instance> walls = room.walls;
    for (dai_render_instance &w : room.walls) w.color = VIOLET;
    CHECK(update(room, { WHOLE_ROOM, other }) == DAI_OK, "added: %s", dai_render_last_error(room.r));
    room.walls = walls;
    check_look("kept beside a new one", room.middle(MIDDLE, right, room.smooth), RED);
    CHECK(update(room, { WHOLE_ROOM }) == DAI_OK, "removed: %s", dai_render_last_error(room.r));
    check_look("kept when one leaves", room.middle(MIDDLE, right, room.smooth), RED);
    for (dai_render_instance &w : room.walls) w.color = VIOLET;
    const dai_reflection_probe moved{ { 0, 0, 0 }, { 0, 0, 0, 1 }, { ROOM * 2, ROOM * 2, ROOM * 2 + 0.1f } };
    CHECK(update(room, { moved }) == DAI_OK, "moved: %s", dai_render_last_error(room.r));
    room.walls = walls;
    check_look("another box is taken anew", room.middle(MIDDLE, right, room.smooth), VIOLET);
}

// A frame larger than a probe picture is not rebuilt: the faces are drawn into its corner.
void test_in_a_corner(Room &room) {
    std::printf("[8] in the corner of a larger frame\n");
    CHECK(dai_render_resize(room.r, 320, 200) == DAI_OK, "resize: %s", dai_render_last_error(room.r));
    CHECK(room.take({ WHOLE_ROOM }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    CHECK(dai_render_resize(room.r, WIDTH, HEIGHT) == DAI_OK, "resize: %s", dai_render_last_error(room.r));
    test_sides(room);
    test_place(room);
}

}  // namespace

// Faces drawn with another sample count than the host's would rebuild all targets for
// each face and build every pipeline a second time.
void test_same_samples() {
    std::printf("[10] the host's sample count\n");
    Room room;
    if (!room.open(4)) { CHECK(false, "no renderer"); return; }
    dai_effects fx{};
    fx.enabled = 1;
    fx.antialias = DAI_ANTIALIAS_TAA;       // draws one sample per pixel whatever `msaa` says
    dai_render_effects(room.r, &fx);
    room.middle(MIDDLE, turn(0, 1, 0, 0.3f), room.smooth);
    CHECK(room.take({ WHOLE_ROOM }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    // without the averaging the host needs its 4 samples, which nothing may have used yet
    fx.antialias = DAI_ANTIALIAS_OFF;
    dai_render_effects(room.r, &fx);
    const double built = dai_render_pipeline_ms(room.r);
    room.middle(MIDDLE, turn(0, 1, 0, 0.3f), room.smooth);
    CHECK(dai_render_pipeline_ms(room.r) > built, "the faces were drawn with 4 samples");
    dai_render_destroy(room.r);
}

int main() {
    Room room;
    if (!room.open()) return 1;
    const Picture before = room.draw(MIDDLE, turn(0, 1, 0, 0.3f), room.smooth);
    CHECK(room.take({ WHOLE_ROOM }) == DAI_OK, "probe: %s", dai_render_last_error(room.r));
    test_sides(room);
    test_place(room);
    test_roughness(room);
    test_boxes(room, before);
    test_update(room);
    test_spread(room);
    std::printf("[7] without\n");
    CHECK(dai_render_reflection_probes(room.r, nullptr, 0, nullptr, 0) == DAI_OK, "could not be removed");
    CHECK(room.draw(MIDDLE, turn(0, 1, 0, 0.3f), room.smooth) == before, "the first picture did not come back");
    test_in_a_corner(room);
    dai_render_destroy(room.r);
    test_same_samples();
    std::printf("reflection probes: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
