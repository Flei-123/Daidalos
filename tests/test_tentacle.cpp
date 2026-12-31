// A long chain without an engine: lengths, bends, jumps and obstacles through idle,
// reach, wrap, letting go, retract and a given curve, and the cost of a tick.
//
//   ./build/test_tentacle

#include "figure/spline.hpp"
#include "figure/tentacle.hpp"

#include "daidalos.h"

#include <chrono>
#include <cstdio>
#include <cstring>

using namespace daifigure;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s\n", what); } \
} while (0)

namespace {

const float DT = 1.0f / 60;
const int JOINTS = 24;
const float SPEED = 2.5f;

ChainShape arm(int joints = JOINTS) {
    ChainShape s;
    s.max_bend = tentacle_bend(joints);
    s.length.assign(joints, 2.4f / joints);
    for (int i = 0; i <= joints; ++i) s.radius.push_back(0.11f - 0.09f * i / joints);
    return s;
}

Solid post(float x, float z) {
    Solid s;
    s.shape = DAI_SHAPE_CYLINDER;
    s.half = { 0.15f, 1.5f, 0.15f };
    s.position = { x, 1.5f, z };
    return s;
}

Obstacles room() {
    Obstacles o;
    o.solids.push_back(post(0.9f, 0));
    Solid wall;
    wall.half = { 0.1f, 2, 2 };
    wall.position = { -1.3f, 2, 0 };
    o.solids.push_back(wall);
    o.ground = [](dai_vec3, float *height) { *height = 0; return true; };
    return o;
}

struct Worst {
    float bend = 0, stretch = 0, jump = 0, depth = 0;
};

void measure(const ChainShape &s, const Obstacles &o, const std::vector<dai_vec3> &before, const TentacleState &now,
             Worst *w) {
    const std::vector<dai_vec3> &p = now.point;
    for (size_t i = 1; i < p.size(); ++i) {
        w->stretch = std::max(w->stretch, std::fabs(length(sub(p[i], p[i - 1])) - s.length[i - 1]) / s.length[i - 1]);
        if (!before.empty()) w->jump = std::max(w->jump, length(sub(p[i], before[i])));
        if (i < 2) continue;
        const float c = dot(unit(sub(p[i], p[i - 1])), unit(sub(p[i - 1], p[i - 2])));
        w->bend = std::max(w->bend, std::acos(std::max(-1.f, std::min(1.f, c))));
    }
    w->depth = std::max(w->depth, tentacle_depth(s, o, p));
}

Worst run(const ChainShape &s, const Obstacles &o, const Order &order, TentacleState *state, float seconds) {
    const Base base{ { 0, 0.5f, 0 }, { 0, 1, 0 }, { 1, 0, 0 } };
    Worst w;
    for (int i = 0; i < (int)(seconds / DT); ++i) {
        const std::vector<dai_vec3> before = state->point;
        tentacle_step(s, base, order, o, DT, state);
        measure(s, o, before, *state, &w);
    }
    return w;
}

void check(const char *phase, const Worst &w, int joints = JOINTS) {
    std::printf("  %-10s bend %4.1f deg, stretch %.4f %%, jump %.1f cm, depth %.1f mm\n", phase,
                w.bend * 57.2958f, w.stretch * 100, w.jump * 100, w.depth * 1000);
    CHECK(w.bend <= tentacle_bend(joints) + 0.01f, "bend limit");
    CHECK(w.stretch < 0.001f, "segment length");
    CHECK(w.jump < 2.2f * SPEED * DT, "no jump between ticks");
    CHECK(w.depth < 0.008f, "through nothing");
}

float height_turned(const TentacleState &s, dai_vec3 axis) {
    float turned = 0;
    for (size_t i = 1; i < s.point.size(); ++i) {
        const float a = std::atan2(s.point[i - 1].z - axis.z, s.point[i - 1].x - axis.x);
        const float b = std::atan2(s.point[i].z - axis.z, s.point[i].x - axis.x);
        float d = b - a;
        while (d > 3.14159265f) d -= 6.2831853f;
        while (d < -3.14159265f) d += 6.2831853f;
        if (length(sub({ s.point[i].x, 0, s.point[i].z }, { axis.x, 0, axis.z })) < 0.45f) turned += d;
    }
    return std::fabs(turned);
}

void behaviours() {
    const ChainShape s = arm();
    const Obstacles o = room();
    TentacleState state;
    Order order;
    check("idle", run(s, o, order, &state, 4));

    order.want = Want::reach;
    order.target = { -0.7f, 1.4f, 0.9f };
    check("reach", run(s, o, order, &state, 3));
    CHECK(length(sub(state.point.back(), order.target)) < 0.08f, "tip on the target");

    order.target = { -2.5f, 1.0f, 0 };          // behind the wall
    check("wall", run(s, o, order, &state, 3));

    order.want = Want::wrap;
    order.post = { { 0.9f, 1.1f, 0 }, 0.15f, 0 };
    check("wrap", run(s, o, order, &state, 4));
    const float turned = height_turned(state, order.post.centre);
    std::printf("  round the post: %.0f deg\n", turned * 57.2958f);
    CHECK(turned > 4.2f, "wraps the post");

    order.want = Want::idle;
    check("release", run(s, o, order, &state, 4));
    CHECK(height_turned(state, { 0.9f, 0, 0 }) < 1.5f, "lets the post go");

    order.want = Want::retract;
    check("retract", run(s, o, order, &state, 3));
    CHECK(length(sub(state.point.back(), { 0, 0.5f, 0 })) < 1.0f, "tip drawn in");
}

void long_and_short() {
    for (int joints : { 12, 40 }) {
        const ChainShape s = arm(joints);
        TentacleState state;
        Order order;
        order.want = Want::reach;
        order.target = { 0.2f, 1.2f, 1.1f };
        Obstacles open = room();
        open.solids.erase(open.solids.begin());     // no post in the way of the reach
        check(joints == 12 ? "12 joints" : "40 joints", run(s, open, order, &state, 4), joints);
        std::printf("  tip off by %.1f cm\n", length(sub(state.point.back(), order.target)) * 100);
        CHECK(length(sub(state.point.back(), order.target)) < 0.1f, "reaches with any number of joints");
    }
}

float off_curve(const std::vector<dai_vec3> &curve, dai_vec3 p) {
    float nearest = 1e9f;
    for (size_t i = 1; i < curve.size(); ++i) {
        const dai_vec3 way = sub(curve[i], curve[i - 1]);
        const float t = std::max(0.f, std::min(1.f, dot(sub(p, curve[i - 1]), way) / dot(way, way)));
        nearest = std::min(nearest, length(sub(p, add(curve[i - 1], scaled(way, t)))));
    }
    return nearest;
}

// An S through three uneven points, longer than the arm.
const std::vector<dai_vec3> HANDLES = { { 0.1f, 1.0f, 0.1f }, { -0.5f, 1.5f, 0.4f }, { 0.3f, 2.3f, 0.9f }, { 0.9f, 2.4f, 1.6f } };

void along_a_curve() {
    const ChainShape s = arm();
    const Base base{ { 0, 0.5f, 0 }, { 0, 1, 0 }, { 1, 0, 0 } };
    const std::vector<dai_vec3> curve = spline_through(base.position, base.along, HANDLES);
    for (const dai_vec3 &handle : HANDLES) CHECK(off_curve(curve, handle) < 1e-4f, "the curve meets its handles");
    Order order;
    order.want = Want::path;
    order.path = HANDLES;

    order.exact = true;
    TentacleState rig;
    tentacle_step(s, base, order, Obstacles(), DT, &rig);
    float off = 0, stretch = 0;
    for (size_t i = 1; i < rig.point.size(); ++i) {
        off = std::max(off, off_curve(curve, rig.point[i]));
        stretch = std::max(stretch, std::fabs(length(sub(rig.point[i], rig.point[i - 1])) - s.length[i - 1]));
    }
    std::printf("  rig: %.2f mm off its curve after one tick\n", off * 1000);
    CHECK(off < 1e-3f, "a rig lies on its curve at once");
    CHECK(stretch < 1e-5f, "a rig keeps its lengths");

    order.exact = false;
    TentacleState alive;
    const Obstacles open;
    check("path", run(s, open, order, &alive, 4));
    off = 0;
    for (const dai_vec3 &p : alive.point) off = std::max(off, off_curve(curve, p));
    std::printf("  alive: %.1f cm off its curve\n", off * 100);
    CHECK(off < 0.06f, "a living chain settles on the curve");
    order = Order();
    check("path left", run(s, open, order, &alive, 2));

    order.want = Want::path;                    // no handles, or all in one place: straight on, no NaN
    order.exact = true;
    order.path = { base.position, base.position };
    tentacle_step(s, base, order, open, DT, &rig);
    CHECK(length(sub(rig.point.back(), { 0, 2.9f, 0 })) < 1e-3f, "handles without a direction leave it straight");
}

void same_run_same_shape() {
    TentacleState a, b;
    Order order;
    order.want = Want::wrap;
    order.post = { { 0.9f, 1.1f, 0 }, 0.15f, 0 };
    run(arm(), room(), order, &a, 2);
    run(arm(), room(), order, &b, 2);
    CHECK(std::memcmp(a.point.data(), b.point.data(), a.point.size() * sizeof(dai_vec3)) == 0, "deterministic");
}

void cost() {
    const ChainShape s = arm();
    const Obstacles o = room();
    TentacleState states[8];
    Order orders[8];
    for (int i = 0; i < 8; ++i) {
        states[i].phase = (float)i;
        orders[i].want = (Want)(i % 3);
        orders[i].target = { -0.7f, 1.2f, 0.5f };
        orders[i].post = { { 0.9f, 1.1f, 0 }, 0.15f, 0 };
    }
    const Base base{ { 0, 0.5f, 0 }, { 0, 1, 0 }, { 1, 0, 0 } };
    const int ticks = 600;
    const auto start = std::chrono::steady_clock::now();
    for (int t = 0; t < ticks; ++t)
        for (int i = 0; i < 8; ++i) tentacle_step(s, base, orders[i], o, DT, &states[i]);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / ticks;
    std::printf("  8 x %d joints: %.3f ms per tick\n", JOINTS, ms);
    CHECK(ms < 0.5, "8 tentacles under 0.5 ms");
}

}  // namespace

int main() {
    behaviours();
    long_and_short();
    along_a_curve();
    same_run_same_shape();
    cost();
    std::printf("test_tentacle: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
