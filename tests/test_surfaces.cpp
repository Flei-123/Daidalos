// Friction, named surfaces and torque through the engine and the scene file,
// held against numbers that can be worked out by hand.
#include "daidalos.h"
#include "dai_doc.h"
#include "dai_scene.h"

#include <cmath>
#include <cstdio>
#include <cstring>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace {

constexpr float kGravity = 9.81f;
constexpr float kPi = 3.14159265f;

dai_world *make_world() {
    dai_config cfg{};
    cfg.tick_hz = 60; cfg.max_bodies = 64; cfg.physics_threads = 1; cfg.seed = 7;
    cfg.snapshot_ring = 128;
    dai_world *w = nullptr;
    dai_create(&cfg, &w);
    return w;
}

dai_body_desc floor_desc() {
    dai_body_desc f{};
    f.shape = DAI_SHAPE_BOX; f.motion = DAI_STATIC;
    f.half_extent = { 500, 0.5f, 500 }; f.position = { 0, -0.5f, 0 }; f.rotation = { 0, 0, 0, 1 };
    return f;
}

dai_body_desc ball_desc(float radius) {
    dai_body_desc b{};
    b.shape = DAI_SHAPE_SPHERE; b.motion = DAI_DYNAMIC;
    b.half_extent = { radius, radius, radius }; b.position = { 0, radius, 0 }; b.rotation = { 0, 0, 0, 1 };
    b.no_sleeping = 1;
    return b;
}

void step(dai_world *w, int ticks) { for (int i = 0; i < ticks; ++i) dai_step(w); }

dai_vec3 velocity(dai_world *w, dai_body b, bool angular = false) {
    dai_vec3 lin{}, ang{};
    dai_body_get_velocity(w, b, &lin, &ang);
    return angular ? ang : lin;
}

// Metres a box travels in two seconds on a slope, emulated by tilted gravity.
float slide(float degrees, const dai_surface &surface) {
    dai_world *w = make_world();
    dai_body_desc f = floor_desc();
    f.friction_static = surface.friction_static; f.friction_kinetic = surface.friction_kinetic;
    dai_body_create(w, &f);
    dai_body_desc b{};
    b.shape = DAI_SHAPE_BOX; b.motion = DAI_DYNAMIC; b.no_sleeping = 1;
    b.half_extent = { 0.5f, 0.1f, 0.5f }; b.position = { 0, 0.1f, 0 }; b.rotation = { 0, 0, 0, 1 };
    b.friction_static = surface.friction_static; b.friction_kinetic = surface.friction_kinetic;
    dai_body box = dai_body_create(w, &b);
    step(w, 60);
    const float angle = degrees * kPi / 180.0f;
    dai_set_gravity(w, { kGravity * std::sin(angle), -kGravity * std::cos(angle), 0 });
    dai_transform from{}, to{};
    dai_body_get(w, box, &from);
    step(w, 120);
    dai_body_get(w, box, &to);
    dai_destroy(w);
    return to.position.x - from.position.x;
}

void test_static_and_kinetic() {
    std::printf("[1] a box holds up to the static angle, then slides with the kinetic value\n");
    const dai_surface s{ 0.7f, 0.4f, 0, 0 };                 // atan 0.7 = 34.99 deg
    const float held = slide(33.0f, s), moved = slide(40.0f, s);
    const float angle = 40.0f * kPi / 180.0f;
    const float expected = 0.5f * kGravity * (std::sin(angle) - 0.4f * std::cos(angle)) * 4.0f;
    std::printf("  33 deg: %.4f m, 40 deg: %.3f m (computed %.3f)\n", held, moved, expected);
    CHECK(std::fabs(held) < 0.02f, "slid below the static angle: %f", held);
    CHECK(std::fabs(moved - expected) < 0.4f, "slide %f, expected %f", moved, expected);
}

void test_rolling() {
    std::printf("[2] a ball coasts to a stop with 5/7 * rolling friction * g\n");
    dai_world *w = make_world();
    dai_body_desc f = floor_desc();
    f.friction_static = 0.8f;
    dai_body_create(w, &f);
    dai_body_desc b = ball_desc(0.5f);
    b.friction_static = 0.8f; b.friction_rolling = 0.05f;
    b.linear_velocity = { 4, 0, 0 }; b.angular_velocity = { 0, 0, -8 };
    dai_body ball = dai_body_create(w, &b);
    step(w, 30);
    const float before = velocity(w, ball).x;
    step(w, 120);
    const float decel = (before - velocity(w, ball).x) / 2.0f;
    const float expected = 5.0f / 7.0f * 0.05f * kGravity;
    std::printf("  deceleration %.3f m/s2 (computed %.3f)\n", decel, expected);
    CHECK(std::fabs(decel - expected) < 0.04f, "rolling deceleration %f", decel);
    step(w, 1200);
    CHECK(std::fabs(velocity(w, ball).x) < 0.1f, "ball never stopped: %f", velocity(w, ball).x);
    dai_destroy(w);
}

void test_torque() {
    std::printf("[3] a torque spins a free body up by T / I\n");
    dai_world *w = make_world();
    dai_set_gravity(w, { 0, 0, 0 });
    dai_body_desc b = ball_desc(0.5f);
    b.density = 1000.0f;
    b.torque = { 0, 10.0f, 0 };
    dai_body ball = dai_body_create(w, &b);
    step(w, 60);
    const float mass = 1000.0f * 4.0f / 3.0f * kPi * 0.125f;
    const float expected = 10.0f / (0.4f * mass * 0.25f);     // I = 2/5 m r^2, one second
    const float spin = velocity(w, ball, true).y;
    CHECK(std::fabs(spin - expected) < 0.02f * expected, "spin %f, expected %f", spin, expected);
    dai_body_set_torque(w, ball, { 0, 0, 0 });
    step(w, 60);
    CHECK(std::fabs(velocity(w, ball, true).y - spin) < 0.02f * expected, "torque did not stop");
    dai_destroy(w);
}

void test_change_and_rollback() {
    std::printf("[4] friction changed at runtime is rewound and replayed\n");
    dai_world *w = make_world();
    dai_body_desc f = floor_desc();
    dai_body ground = dai_body_create(w, &f);
    dai_body_desc b{};
    b.shape = DAI_SHAPE_BOX; b.motion = DAI_DYNAMIC; b.no_sleeping = 1;
    b.half_extent = { 0.5f, 0.1f, 0.5f }; b.position = { 0, 0.1f, 0 }; b.rotation = { 0, 0, 0, 1 };
    b.linear_velocity = { 12, 0, 0 };
    dai_body box = dai_body_create(w, &b);
    step(w, 30);
    const dai_tick before = dai_current_tick(w);
    step(w, 10);
    dai_surface ice{};
    CHECK(dai_surface_preset("ice", &ice) == 1, "no ice preset");
    CHECK(dai_body_set_surface(w, ground, &ice) == DAI_OK, "set_surface");
    CHECK(dai_body_set_surface(w, box, &ice) == DAI_OK, "set_surface");
    step(w, 30);
    const uint64_t first = dai_checksum(w);
    CHECK(dai_rollback_to(w, before) == DAI_OK, "rollback failed: %s", dai_last_error(w));
    CHECK(dai_checksum(w) == first, "replay after rollback differs");
    dai_surface now{};
    dai_body_get_surface(w, ground, &now);
    CHECK(now.friction_static == ice.friction_static, "surface lost: %f", now.friction_static);
    CHECK(dai_seek_to(w, before) == DAI_OK, "seek failed");
    dai_body_get_surface(w, ground, &now);
    CHECK(now.friction_static == 0.6f, "old surface not restored: %f", now.friction_static);
    dai_destroy(w);
}

// Sliding friction coefficient of a box pushed at 6 m/s, loaded from scene text.
float friction_in_scene(const char *floor_lines, const char *box_lines) {
    char text[1024];
    std::snprintf(text, sizeof(text),
                  "daidalos-scene 1\n\nnode 1\n  name Floor\n  motion 0\n  pos 0 -0.5 0\n"
                  "  extent 200 0.5 200\n%send\n\nnode 2\n  name Box\n  motion 2\n  pos 0 0.1 0\n"
                  "  extent 0.5 0.1 0.5\n%send\n", floor_lines, box_lines);
    dai_doc *doc = dai_doc_create();
    char error[256] = { 0 };
    if (dai_doc_from_text(doc, text, std::strlen(text), error, sizeof(error)) != DAI_OK) {
        std::printf("  scene refused: %s\n", error);
        dai_doc_destroy(doc);
        return -1.0f;
    }
    dai_world *w = make_world();
    dai_scene *scene = dai_scene_create(w);
    dai_doc_sync *sync = dai_doc_sync_create(doc, scene);
    dai_doc_sync_apply(sync);
    dai_body box = dai_scene_body(scene, dai_doc_sync_entity(sync, dai_doc_find(doc, "Box")));
    step(w, 10);
    dai_body_set_velocity(w, box, { 6, 0, 0 }, { 0, 0, 0 });
    // Talos picks static or kinetic from the previous step, so the first steps
    // after a push still count as resting.
    step(w, 10);
    const float fast = velocity(w, box).x;
    step(w, 60);
    const float slow = velocity(w, box).x;
    dai_doc_sync_destroy(sync);
    dai_scene_destroy(scene);
    dai_destroy(w);
    dai_doc_destroy(doc);
    return (fast - slow) / kGravity;      // over one second
}

void test_scene_file() {
    std::printf("[5] scenes: one friction value as before, separate values and surfaces\n");
    const float old = friction_in_scene("  friction 0.5\n", "  friction 0.5\n");
    const float both = friction_in_scene("  friction 0.5\n  kineticfriction 0.5\n",
                                         "  friction 0.5\n  kineticfriction 0.5\n");
    const float ice = friction_in_scene("  surface ice\n", "  surface ice\n");
    const float kinetic = friction_in_scene("  friction 0.9\n  kineticfriction 0.25\n",
                                            "  friction 0.9\n  kineticfriction 0.25\n");
    std::printf("  sliding friction: one value %.3f, ice %.3f, 0.9/0.25 %.3f\n", old, ice, kinetic);
    CHECK(old == both, "one value %f differs from two equal values %f", old, both);
    CHECK(std::fabs(old - 0.5f) < 0.02f, "one value 0.5 slides with %f", old);
    CHECK(std::fabs(ice - 0.05f) < 0.01f, "ice slides with %f", ice);
    CHECK(std::fabs(kinetic - 0.25f) < 0.02f, "kinetic value ignored: %f", kinetic);
    CHECK(friction_in_scene("  surface lava\n", "") < 0.0f, "an unknown surface was accepted");
}

}  // namespace

int main() {
    test_static_and_kinetic();
    test_rolling();
    test_torque();
    test_change_and_rollback();
    test_scene_file();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
