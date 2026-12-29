// The body of a figure without an engine: planted limbs, turning, carrying,
// two-bone reach, look limits and the upper body layer.
//
//   ./build/test_figure

#include "figure/gait.hpp"
#include "figure/rig.hpp"

#include <cstdio>

using namespace daifigure;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s\n", what); } \
} while (0)

namespace {

const float DT = 1.0f / 60;

// Stairs rising along -Z, 0.2 m per 0.3 m.
bool stairs(dai_vec3 from, float *height) {
    *height = 0.2f * std::fmax(0.0f, std::floor(-from.z / 0.3f));
    return true;
}

Gait two_legs() {
    Gait gait;
    gait.limbs.resize(2);
    gait.limbs[0].home = { -0.12f, 0, 0 };
    gait.limbs[1].home = { 0.12f, 0, 0 };
    gait.limbs[1].group = 1;
    return gait;
}

void walking_up_stairs() {
    Gait gait = two_legs();
    dai_vec3 at{};
    bool slid = false, floating = false, both_up = false;
    dai_vec3 before[2]{};
    bool was_down[2]{};
    for (int tick = 0; tick < 240; ++tick) {
        float height = 0;
        stairs(at, &height);
        at.y = height;
        gait.update(at, 0, { 0, 0, -1 }, DT, stairs);
        both_up = both_up || (gait.limbs[0].swing < 1 && gait.limbs[1].swing < 1);
        for (int i = 0; i < 2; ++i) {
            const bool down = gait.limbs[i].swing >= 1;
            const dai_vec3 foot = gait.foot(i);
            if (down && was_down[i]) slid = slid || length(sub(foot, before[i])) > 1e-6f;
            float ground = 0;
            stairs(foot, &ground);
            if (down) floating = floating || std::fabs(foot.y - ground) > 1e-4f;
            was_down[i] = down;
            before[i] = foot;
        }
        at.z -= DT;
    }
    CHECK(!slid, "a planted foot does not move");
    CHECK(!floating, "a planted foot sits on its step");
    CHECK(!both_up, "one group swings at a time");
}

void turning_and_carrying() {
    Gait gait;
    gait.stride = 0.35f;
    gait.limbs.resize(1);
    gait.limbs[0].home = { -0.4f, 0, -0.45f };
    const Ground flat = [](dai_vec3, float *height) { *height = 0; return true; };
    gait.update({}, 0, {}, DT, flat);
    const dai_vec3 first = gait.foot(0);
    gait.update({}, 3.14159265f, {}, DT, flat);
    CHECK(length(sub(gait.foot(0), first)) < 0.3f, "turning round steps, it does not jump");
    const dai_vec3 planted = gait.limbs[0].planted;
    gait.carry({ 1, 0, 0 });
    CHECK(std::fabs(gait.limbs[0].planted.x - planted.x - 1) < 1e-5f, "a moving floor takes the foot along");
}

// root (0,1,0) - mid (0,0.5,0.02) - end (0,0,0)
Skeleton leg_skeleton(Pose *pose) {
    pose->trs.assign(30, 0);
    for (int i = 0; i < 3; ++i) {
        pose->set_rotation(i, { 0, 0, 0, 1 });
        for (int k = 7; k < 10; ++k) pose->trs[i * 10 + k] = 1;
    }
    pose->set_position(0, { 0, 1, 0 });
    pose->set_position(1, { 0, -0.5f, 0.02f });
    pose->set_position(2, { 0, -0.5f, -0.02f });
    return { { "hip", "knee", "ankle" }, { -1, 0, 1 } };
}

void reaching_and_looking() {
    Pose pose;
    const Skeleton s = leg_skeleton(&pose);
    const dai_vec3 target{ 0.1f, 0.3f, 0.2f };
    reach(s, &pose, 0, 1, 2, target, { 0, 0, 1 });
    CHECK(length(sub(placed(s, pose, 2).position, target)) < 1e-3f, "the end reaches the target");
    CHECK(placed(s, pose, 1).position.z > 0.2f, "the knee bends forwards");
    reach(s, &pose, 0, 1, 2, { 0, -5, 0 }, { 0, 0, 1 });
    CHECK(std::fabs(length(sub(placed(s, pose, 2).position, placed(s, pose, 0).position)) - 1.0f) < 1e-2f,
          "out of reach it stretches towards it");

    Pose stride;
    const Skeleton w = leg_skeleton(&stride);
    const dai_vec3 behind{ 0, 0, 0.5f };
    settle(w, &stride, { { 0, 1, 2, behind } }, 0.3f);
    reach(w, &stride, 0, 1, 2, behind, { 0, 0, 1 });
    CHECK(length(sub(placed(w, stride, 2).position, behind)) < 0.01f, "the hips come down for a long step");

    Pose head;
    const Skeleton h = leg_skeleton(&head);
    look(h, &head, 0, { 0, 1, -5 }, { 0, 0, 1 }, 1.0f);
    CHECK(std::fabs(2 * std::acos(std::fabs(head.rotation(0).w)) - 1.0f) < 1e-3f, "the neck stops at its limit");
}

void upper_body() {
    Pose pose, other;
    const Skeleton s = leg_skeleton(&pose);
    leg_skeleton(&other);
    other.set_position(0, { 9, 9, 9 });
    other.set_position(2, { 7, 0, 0 });
    layer(s, &pose, other, 1);
    CHECK(pose.position(0).x == 0 && pose.position(2).x == 7, "only the branch comes from the other clip");
}

}  // namespace

int main() {
    walking_up_stairs();
    turning_and_carrying();
    reaching_and_looking();
    upper_body();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
