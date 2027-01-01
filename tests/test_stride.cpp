// Walking by distance and looks that take time, without an engine.
//
//   ./build/test_stride

#include "figure/foot_lock.hpp"
#include "figure/gait_measure.hpp"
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

// Two legs walking on the spot at 1 m/s: down and going back for 60 % of the cycle.
std::vector<LegSamples> treadmill(float speed, float lift) {
    std::vector<LegSamples> legs(2);
    const int frames = 30;
    for (int l = 0; l < 2; ++l) {
        legs[l] = { {}, 0.9f, 0.07f };
        for (int i = 0; i < frames; ++i) {
            const float u = std::fmod((float)i / frames + l * 0.5f, 1.0f), span = speed * 0.6f;
            const bool down = u < 0.6f;
            const float z = down ? span * (0.5f - u / 0.6f) : span * ((u - 0.6f) / 0.4f - 0.5f);
            const float y = 0.07f + (down ? 0 : lift * std::sin(3.14159265f * (u - 0.6f) / 0.4f));
            legs[l].frames.push_back({ { { 0, y, z }, { 0, y - 0.06f, z + 0.13f } } });
        }
    }
    return legs;
}

void a_walk_is_read_from_its_feet() {
    const GaitMeasure walk = measure_gait(treadmill(1.0f, 0.15f), 1.0f / 30, nullptr);
    CHECK(std::fabs(walk.speed[1] - 1.0f) < 0.1f && std::fabs(walk.speed[0]) < 0.01f, "the travel of a walk on the spot");
    CHECK((walk.contacts[5] & 1) && !(walk.contacts[24] & 1), "a foot is planted while it goes back, not in the air");
    const GaitMeasure shuffle = measure_gait(treadmill(1.0f, 0.0f), 1.0f / 30, nullptr);
    CHECK(shuffle.speed[0] == 0 && shuffle.speed[1] == 0, "feet that never lift do not travel");
    const GaitMeasure still = measure_gait(treadmill(0.0f, 0.0f), 1.0f / 30, nullptr);
    CHECK(still.speed[1] == 0 && still.contacts[0] == 3, "a stand has both feet down and goes nowhere");
}

void a_planted_foot_stays_until_it_is_left_behind() {
    FootLock lock;
    FootTick tick;
    tick.sole = { { { 0, 0, 0 }, { 0, 0, 0.1f } } };
    tick.planted = true;
    tick.limit = 0.2f;
    tick.lift = 0.05f;
    tick.dt = DT;
    hold_foot(&lock, tick);
    for (dai_vec3 &p : tick.sole.at) p.z += 0.1f;
    hold_foot(&lock, tick);
    CHECK(lock.held && std::fabs(lock.offset.z + 0.1f) < 1e-5f, "the offset takes back what the clip carried it away");
    for (dai_vec3 &p : tick.sole.at) p.z += 0.2f;
    hold_foot(&lock, tick);
    CHECK(!lock.held && foot_stepping(lock), "too far behind: it is let go with a step");
    for (int i = 0; i < 30; ++i) hold_foot(&lock, tick);
    CHECK(lock.held && std::fabs(lock.offset.z) < 1e-5f, "and holds again where it came down");
}

// A fast walk has its foot in the air for a few ticks only: what it was off its clip has to be
// gone by then, or it adds up until a planted foot shuffles.
void a_short_swing_leaves_nothing_over() {
    FootLock lock;
    FootTick tick;
    tick.sole = { { { 0, 0, 0 }, { 0, 0, 0.1f } } };
    tick.planted = true;
    tick.limit = 0.2f;
    tick.dt = DT;
    for (int step = 0; step < 8; ++step) {
        tick.planted = true;
        hold_foot(&lock, tick);
        for (dai_vec3 &p : tick.sole.at) p.x += 0.08f;      // a curve carries the clip's foot aside
        hold_foot(&lock, tick);
        CHECK(lock.held && std::fabs(lock.offset.x + 0.08f) < 1e-5f, "held from where it came down this time");
        tick.planted = false;
        for (int ahead = 3; ahead > 0; --ahead) {
            tick.air = (float)ahead * DT;
            hold_foot(&lock, tick);
        }
        CHECK(std::fabs(lock.offset.x) < 1e-5f, "the foot comes down on its clip");
        for (dai_vec3 &p : tick.sole.at) p.x -= 0.08f;
    }
    const std::vector<uint8_t> contacts = { 1, 1, 0, 0, 0, 0, 0, 0, 0, 0 };
    CHECK(std::fabs(share_until_planted(contacts, 0, 7.0f / 9, 1) - 0.3f) < 1e-5f, "three samples until it is down");
    CHECK(std::fabs(share_until_planted(contacts, 0, 3.0f / 9, -1) - 0.2f) < 1e-5f, "backwards it counts the other way");
}

}  // namespace

int main() {
    a_short_swing_leaves_nothing_over();
    a_walk_is_read_from_its_feet();
    a_planted_foot_stays_until_it_is_left_behind();
    walk_follows_the_way();
    closing_step_keeps_the_planted_foot();
    looks_are_remembered_while_they_show();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
