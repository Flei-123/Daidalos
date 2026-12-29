// Walking by distance and looks that take time, without an engine.
//
//   ./build/test_stride

#include "figure/stride.hpp"
#include "game/face/gaze_track.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace daifigure;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s\n", what); } \
} while (0)

namespace {

const float DT = 1.0f / 60;

void walk_follows_the_way() {
    Walk walk;
    for (int i = 0; i < 60; ++i) walk_step(&walk, 0, DT);
    CHECK(!walk.walked && walk.standing > 0.9f, "somebody who never moved stands");
    walk_step(&walk, 0.02f, DT);
    CHECK(walk_moving(walk) && walk.going == 0, "setting off from a stand begins the blend");
    for (int i = 0; i < 59; ++i) walk_step(&walk, 0.02f, DT);
    CHECK(std::fabs(walk.covered - 1.2f) < 1e-4f, "the covered way is the sum of the steps");
    walk_step(&walk, -0.02f, DT);
    CHECK(walk.covered < 1.2f, "walking backwards runs the clip backwards");
    walk_step(&walk, 0, DT);
    CHECK(!walk_moving(walk) && walk.walked, "it stops with the node");
}

// Two legs below a root, straight down.
Skeleton legs() {
    Skeleton s;
    s.names = { "hips", "thigh_l", "knee_l", "ankle_l", "thigh_r", "knee_r", "ankle_r" };
    s.parents = { -1, 0, 1, 2, 0, 4, 5 };
    return s;
}

Pose stance(float left, float right) {
    Pose p;
    p.trs.assign(7 * 10, 0);
    const dai_vec3 places[] = { { 0, 1, 0 }, { 0.1f, 0, 0 }, { 0, -0.45f, 0.05f }, { 0, -0.45f, left },
                                { -0.1f, 0, 0 }, { 0, -0.45f, 0.05f }, { 0, -0.45f, right } };
    for (int i = 0; i < 7; ++i) {
        p.set_position(i, places[i]);
        p.set_rotation(i, { 0, 0, 0, 1 });
        p.trs[(size_t)i * 10 + 7] = p.trs[(size_t)i * 10 + 8] = p.trs[(size_t)i * 10 + 9] = 1;
    }
    return p;
}

void closing_step_keeps_the_planted_foot() {
    const Skeleton s = legs();
    const Pose walked = stance(0.3f, -0.25f), idle = stance(-0.05f, -0.05f);
    float lands[2];
    closing_landings(s, walked, idle, lands);
    CHECK(lands[0] > 0 && lands[1] > lands[0], "the foot further off comes down first");
    const int ankles[] = { 3, 6 };
    float slid = 0;
    for (float since = 0; since <= lands[0] + 1e-4f; since += DT) {
        Pose pose = idle;
        closing_step(s, walked, since, &pose);
        const dai_vec3 now = placed(s, pose, ankles[1]).position, was = placed(s, walked, ankles[1]).position;
        slid = std::fmax(slid, std::hypot(now.x - was.x, now.z - was.z));
    }
    CHECK(slid < 0.02f, "the waiting foot stays where it stood");
    Pose end = idle;
    closing_step(s, walked, lands[1], &end);
    for (int ankle : ankles) {
        const dai_vec3 a = placed(s, end, ankle).position, b = placed(s, idle, ankle).position;
        CHECK(std::fabs(a.z - b.z) < 0.01f, "both feet end in the stand");
    }
}

void looks_are_remembered_while_they_show() {
    std::vector<daigame::GazeChange> track;
    daigame::note_gaze(&track, "Valve", 0);
    daigame::note_gaze(&track, "Valve", 0.5);
    CHECK(track.size() == 1, "an unchanged look is one entry");
    daigame::note_gaze(&track, "Mara", 1.0);
    daigame::note_gaze(&track, "camera", 1.2);
    CHECK(track.size() == 3, "a change in the middle of a turn keeps what it turns from");
    daigame::note_gaze(&track, "camera", 3.0);
    CHECK(track.size() == 1 && track[0].target == "camera", "what no longer shows is forgotten");
}

}  // namespace

int main() {
    walk_follows_the_way();
    closing_step_keeps_the_planted_foot();
    looks_are_remembered_while_they_show();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
