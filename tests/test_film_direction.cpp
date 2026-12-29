// The film language without a renderer: a framed subject has the asked size and
// place in the picture, stays in sight and the camera moves as written.
//
//   ./build/test_film_direction

#include "direction/motion.hpp"
#include "direction/screen.hpp"
#include "direction/vec.hpp"

#include <cstdio>

using namespace daifilm::direction;

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

bool near(float a, float b, float slack = 0.02f) { return std::fabs(a - b) <= slack; }

// A standing person of 1.75 m at x, facing `facing` degrees.
Subject person(const char *name, float x, float facing) {
    Subject s;
    s.name = name;
    s.person = true;
    s.base = { x, 0, 0 };
    s.eyes = { x, 1.64f, 0 };
    s.height = 1.75f;
    s.width = 0.6f;
    s.facing = facing;
    s.points = { s.eyes, { x, 1.4f, 0 }, { x, 0.9f, 0 }, { x, 0.4f, 0 } };
    return s;
}

const char *below_floor(dai_vec3 p) { return p.y < 0 ? "the ground" : nullptr; }

Obstacles open_ground() {
    Obstacles o;
    o.surfaces(below_floor);
    return o;
}

// Where a point of the world lands, -1..1 across and up.
void project(const Setup &s, dai_vec3 point, float *x, float *y) {
    const dai_vec3 forward = unit(s.look - s.eye), right = right_of(forward), up = cross(right, forward);
    const dai_vec3 to = point - s.eye;
    const float tall = 12.0f / s.lens;
    *x = dot(to, right) / (dot(to, forward) * tall * s.aspect);
    *y = dot(to, up) / (dot(to, forward) * tall);
}

Setup solved(const Frame &f, float aspect = 16.0f / 9, const Obstacles &o = open_ground()) {
    return solve_frame(f, { person("Anna", 0, 0) }, nullptr, aspect, o);
}

void test_size_and_place() {
    Frame f;
    f.size = Size::CLOSE;
    f.angle = 35.0f;
    const Setup s = solved(f);
    CHECK(near(s.picture, 0.4725f), "a close shot shows 0.47 m of a person, not %g", s.picture);
    CHECK(near(s.distance, s.picture * s.lens / 24), "distance follows from size and lens");
    CHECK(s.lens == 75 && s.moved.empty() && s.blocked.empty(), "an open scene needs no compromise");
    float x = 0, y = 0;
    project(s, s.aim, &x, &y);
    CHECK(near(y, 1.0f / 3, 0.04f), "eyes on the upper third, not at %g", y);
    // the camera on the subject's left sees it look to the picture's left: room there
    CHECK(s.gaze < 0 && near(2 * s.at - 1, x, 0.04f) && x > 0.2f, "lead room on the side it looks to: x %g", x);
    f.at = 0.25f;
    const Setup placed = solved(f);
    project(placed, placed.aim, &x, &y);
    CHECK(near(x, -0.5f, 0.05f), "at=0.25 is a quarter from the left, not %g", x);
}

void test_every_size_fits_portrait_and_wide() {
    for (int size = 0; size <= (int)Size::DETAIL; ++size)
        for (float aspect : { 9.0f / 16, 16.0f / 9, 21.0f / 9 }) {
            Frame f;
            f.size = (Size)size;
            const Setup s = solved(f, aspect);
            float x = 0, y = 0;
            project(s, s.aim, &x, &y);
            CHECK(std::fabs(x) < 0.7f && std::fabs(y) < 0.7f, "size %d aspect %g: aim at %g %g", size, aspect, x, y);
        }
}

void test_wall_moves_the_camera() {
    Frame f;
    f.angle = 0.0f;
    Obstacles o = open_ground();
    // a screen half a metre in front of the face
    o.add("Screen", { { 0, 1.2f, 0.5f }, { 0, 0, 0, 1 }, { 0.3f, 1.2f, 0.02f } });
    const Setup s = solved(f, 16.0f / 9, o);
    CHECK(s.blocked.empty() && !s.moved.empty(), "it finds another angle and says so: '%s'", s.moved.c_str());
    CHECK(s.moved.find("Screen") != std::string::npos, "and names what stood there: %s", s.moved.c_str());
    CHECK(o.seen(s.eye, person("Anna", 0, 0).points) >= 0.75f, "the face is seen from there");
    const Setup again = solved(f, 16.0f / 9, o);
    CHECK(length(again.eye - s.eye) == 0 && again.lens == s.lens, "the same input gives the same picture");
}

// A table hides the legs: a close shot does not show them, a full one does.
void test_only_what_the_picture_shows_has_to_be_seen() {
    Obstacles o = open_ground();
    o.add("Table", { { 0, 0.5f, 0.8f }, { 0, 0, 0, 1 }, { 1.2f, 0.5f, 0.3f } });
    Frame f;
    f.angle = 0.0f;
    f.size = Size::CLOSE;
    const Setup close = solved(f, 16.0f / 9, o);
    CHECK(close.moved.empty() && close.blocked.empty(), "a close shot stays: '%s'", close.moved.c_str());
    f.size = Size::FULL;
    CHECK(!solved(f, 16.0f / 9, o).moved.empty(), "a full one looks for a free view");
}

daigame::Camera camera_from(dai_vec3 eye, dai_vec3 look, float fov) {
    daigame::Camera camera;
    camera.eye = eye;
    camera.look = look;
    camera.fov = fov;
    return camera;
}

void test_places_in_the_picture() {
    const Subject anna = person("Anna", 0, 0);
    const daigame::Camera close = camera_from({ 0, 1.6f, 1 }, { 0, 1.6f, 0 }, 25);
    CHECK(shown(close, 1.5f, anna.points).size() == 2, "a close picture shows the face and the chest, not the legs");
    float x = 0, y = 0;
    const dai_vec3 way = look_through(close, 1.5f, 0.4f, -0.7f);
    const bool seen = daifilm::direction::project(close, 1.5f, close.eye + way * 3, &x, &y);
    CHECK(seen && near(x, 0.4f) && near(y, -0.7f), "looking through a place leads back to it: %g %g", x, y);
    // from low and close up into the face: the feet are behind the camera
    Frame2d f;
    const daigame::Camera low = camera_from({ 0, 0.3f, 0.6f }, { 0, 1.6f, 0 }, 40);
    CHECK(outline(low, 1.5f, anna, &f) && f.bottom < -1 && f.top > 0 && f.top < 1.5f,
          "the body goes on below the picture: %g..%g", f.bottom, f.top);
    CHECK(!outline(camera_from({ 0, 1, 3 }, { 0, 1, 6 }, 40), 1.5f, anna, &f), "nothing of who is behind the camera");
}

void test_low_camera_stays_above_ground() {
    Frame f;
    f.height = Height::KNEE;
    f.size = Size::WIDE;
    const Setup s = solved(f);
    CHECK(s.eye.y > 0.2f && s.eye.y < 0.7f, "knee height is %g", s.eye.y);
}

void test_two_people_keep_the_line() {
    const Subject anna = person("Anna", -0.8f, 90), ben = person("Ben", 0.8f, -90);
    Frame a, b;
    a.over = "Ben";
    b.over = "Anna";
    const Setup on_anna = solve_frame(a, { anna }, &ben, 16.0f / 9, open_ground());
    const Setup on_ben = solve_frame(b, { ben }, &anna, 16.0f / 9, open_ground());
    CHECK(on_anna.eye.z * on_ben.eye.z > 0, "both cameras stand on one side: %g %g", on_anna.eye.z, on_ben.eye.z);
    CHECK(on_anna.at != on_ben.at && (on_anna.at - 0.5f) * (on_ben.at - 0.5f) < 0, "they look at each other");
    a.other_side = true;
    CHECK(solve_frame(a, { anna }, &ben, 16.0f / 9, open_ground()).eye.z * on_anna.eye.z < 0, "side=other crosses");
}

void test_moves() {
    Frame f;
    f.motion = Motion::PUSH;
    const Setup s = solved(f);
    const dai_vec3 still{ 0, 0, 0 };
    const float start = length(camera_at(s, f, 0, 4, still).eye - s.aim);
    const float middle = length(camera_at(s, f, 2, 4, still).eye - s.aim);
    const float end = length(camera_at(s, f, 4, 4, still).eye - s.aim);
    CHECK(near(middle, s.distance), "the written framing is met in the middle");
    CHECK(near((start - end) / s.distance / 4, 0.03f, 0.001f), "3 %% nearer each second");
    f.motion = Motion::DOLLY_ZOOM;
    const daigame::Camera a = camera_at(s, f, 0, 4, still), b = camera_at(s, f, 4, 4, still);
    const auto shown = [&](const daigame::Camera &c) { return length(c.eye - s.aim) * std::tan(radians(c.fov) / 2); };
    CHECK(near(shown(a), shown(b), 0.01f) && std::fabs(a.fov - b.fov) > 1, "dolly zoom keeps the size");
    f.motion = Motion::TRACK;
    f.speed = 0.0f;
    const dai_vec3 gone{ 1, 0, 0 };
    CHECK(near(camera_at(s, f, 2, 4, gone).eye.x - s.eye.x, 1), "tracking goes with the subject");
}

// Somebody asleep on the ground, the head at x = -0.8.
void test_who_lies_is_shown_too() {
    Subject lying = person("Anna", 0, 0);
    lying.eyes = { -0.8f, 0.2f, 0 };
    lying.height = 0.4f;
    lying.width = 1.75f;
    lying.points = { lying.eyes, { 0, 0.2f, 0 }, { 0.8f, 0.2f, 0 } };
    Frame f;
    f.angle = 0.0f;
    f.size = Size::FULL;
    const Setup whole = solve_frame(f, { lying }, nullptr, 16.0f / 9, open_ground());
    for (const dai_vec3 &p : lying.points) {
        float x = 0, y = 0;
        project(whole, p, &x, &y);
        CHECK(std::fabs(x) < 0.95f && std::fabs(y) < 0.95f, "a full shot has all of a lying one: %g %g", x, y);
    }
    f.size = Size::CLOSE;
    const Setup close = solve_frame(f, { lying }, nullptr, 16.0f / 9, open_ground());
    float x = 0, y = 0;
    project(close, lying.eyes, &x, &y);
    CHECK(near(y, 1.0f / 3, 0.04f) && std::fabs(x) < 0.5f, "a close one the face: %g %g", x, y);
}

}  // namespace

int main() {
    test_size_and_place();
    test_who_lies_is_shown_too();
    test_every_size_fits_portrait_and_wide();
    test_wall_moves_the_camera();
    test_only_what_the_picture_shows_has_to_be_seen();
    test_places_in_the_picture();
    test_low_camera_stays_above_ground();
    test_two_people_keep_the_line();
    test_moves();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
