// Daidalos - what lies between two ticks of the world (src/game/between/blend.hpp).
//
//   ./build/test_between

#include "between/blend.hpp"

#include <cmath>
#include <cstdio>

using namespace daibetween;

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

static dai_render_instance thing(uint32_t mesh, float x) {
    dai_render_instance t = dai_render_instance_default();
    t.mesh = mesh;
    t.position = { x, 0, 0 };
    return t;
}

static void add(Drawn *d, uint32_t owner, const dai_render_instance &t) {
    d->things.push_back(t);
    d->owners.push_back(owner);
}

static void add_figure(Drawn *d, uint32_t owner, float joint) {
    dai_render_instance t = thing(9, 0);
    t.joint_offset = (uint32_t)(d->joints.size() / 16);
    t.joint_count = 2;
    d->joints.insert(d->joints.end(), 32, joint);
    add(d, owner, t);
    add(d, owner, t);       // two parts on the same joints
}

static void test_pose() {
    const Pose a{ { 0, 0, 0 }, { 0, 0, 0, 1 } }, b{ { 0.1f, 0.2f, 0 }, { 0, std::sin(0.1f), 0, std::cos(0.1f) } };
    const Pose half = blend(a, b, 0.5f);
    CHECK(near(half.position.x, 0.05f) && near(half.position.y, 0.1f), "half way %.3f %.3f", half.position.x, half.position.y);
    CHECK(near(half.rotation.y, std::sin(0.05f)), "half turned %.4f", half.rotation.y);
    const Pose same{ { 0, 0, 0 }, { 0, 0, 0, -1 } };
    CHECK(near(std::fabs(blend(a, same, 0.5f).rotation.w), 1), "q and -q are one turn");
    const Pose away{ { 5, 0, 0 }, { 0, 0, 0, 1 } };
    CHECK(near(blend(a, away, 0.4f).position.x, 0) && near(blend(a, away, 0.6f).position.x, 5), "a jump is not dragged");
    const Pose turned{ { 0, 0, 0 }, { 0, 1, 0, 0 } };
    CHECK(near(blend(a, turned, 0.4f).rotation.w, 1), "nor is a sudden turn");
}

static void test_things() {
    Drawn before, after, out;
    for (int i = 0; i < 3; ++i) {
        add(&before, (uint32_t)i + 1, thing(1, (float)i));
        add(&after, (uint32_t)i + 1, thing(1, (float)i + 0.1f));
    }
    after.things[1].mesh = 2;
    blend(before, after, 0.25f, &out);
    CHECK(out.things.size() == 3 && near(out.things[0].position.x, 0.025f) && near(out.things[2].position.x, 2.025f),
          "they move on by a quarter");
    CHECK(out.things[1].mesh == 1 && near(out.things[1].position.x, 1), "another shape comes half way");
    blend(before, after, 0.75f, &out);
    CHECK(out.things[1].mesh == 2 && near(out.things[1].position.x, 1.1f), "and is there then");
}

// One of a row of the same things goes: the others must not slide into its place.
static void test_comings_and_goings() {
    Drawn before, after, out;
    for (uint32_t i = 0; i < 4; ++i) add(&before, i + 1, thing(1, (float)i));
    for (uint32_t i = 1; i < 5; ++i) add(&after, i + 1, thing(1, (float)i));
    blend(before, after, 0.25f, &out);
    CHECK(out.things.size() == 4, "%zu things, the first is still there, the last not yet", out.things.size());
    for (const dai_render_instance &t : out.things) CHECK(near(t.position.x, std::round(t.position.x)), "slides: %.2f", t.position.x);
    blend(before, after, 0.75f, &out);
    CHECK(out.things.size() == 4 && near(out.things[3].position.x, 4), "the last has come");
}

static void test_joints() {
    Drawn before, after, out;
    add_figure(&before, 1, 0);
    add_figure(&before, 2, 10);
    add_figure(&after, 2, 20);
    blend(before, after, 0.25f, &out);
    CHECK(out.things.size() == 4 && out.joints.size() == 64, "%zu parts, %zu numbers", out.things.size(), out.joints.size());
    if (out.things.size() != 4) return;
    CHECK(out.things[0].joint_offset == out.things[1].joint_offset, "parts of a figure share its joints");
    CHECK(near(out.joints[out.things[0].joint_offset * 16], 12.5f), "the figure that stays moves its joints");
    CHECK(near(out.joints[out.things[2].joint_offset * 16], 0), "the one that goes keeps its own");
}

// For motion blur: the things of a frame as they stood in the last one.
static void test_earlier() {
    Drawn last, now;
    add(&last, 1, thing(1, 0));
    add(&last, 2, thing(1, 5));
    add_figure(&last, 3, 0.5f);
    add(&now, 2, thing(1, 5.1f));       // the first has gone, and one more has come
    add_figure(&now, 3, 0.7f);
    add(&now, 4, thing(1, 9));
    const uint32_t joints_now = (uint32_t)(now.joints.size() / 16);
    std::vector<dai_render_instance> was = earlier(last, now.things.data(), now.owners, joints_now);
    CHECK(was.size() == 4 && near(was[0].position.x, 5), "%zu things, the first was at %.2f", was.size(), was[0].position.x);
    CHECK(was[1].joint_offset == joints_now && was[2].joint_offset == joints_now, "the joints of then lie at %u", was[1].joint_offset);
    CHECK(near(was[3].position.x, 9), "what has just come has not moved");
    was = earlier(last, now.things.data(), now.owners, NO_ROOM);
    CHECK(was[1].joint_offset == now.things[1].joint_offset, "without room it keeps its pose");
    now.things[0].position.x = 50;
    CHECK(near(earlier(last, now.things.data(), now.owners, 0)[0].position.x, 50), "a jump is no way");
}

int main() {
    test_pose();
    test_things();
    test_comings_and_goings();
    test_joints();
    test_earlier();
    std::printf("between: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
