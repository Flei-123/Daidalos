// Springs come to rest, stay out of the body and repeat bit for bit; a clip switch
// by inertialization keeps position and speed.
#include "figure/inertial.hpp"
#include "figure/lean.hpp"

#include <cstdio>
#include <cstring>

using namespace daifigure;

static int failures = 0;
#define CHECK(cond, ...) \
    do { if (!(cond)) { ++failures; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static const float DT = 1.0f / 60.0f;

static Pose rest_pose(const std::vector<dai_vec3> &offsets) {
    Pose p;
    for (const dai_vec3 &o : offsets) p.trs.insert(p.trs.end(), { o.x, o.y, o.z, 0, 0, 0, 1, 1, 1, 1 });
    return p;
}

// A back standing upright with a strand hanging from its top, just behind it.
static const Skeleton SKELETON{ { "hips", "neck", "hair_1", "hair_2", "hair_3" }, { -1, 0, 1, 2, 3 } };
static const std::vector<dai_vec3> OFFSETS{ { 0, 1, 0 }, { 0, 0.5f, 0 }, { 0, 0, -0.14f }, { 0, -0.15f, 0 }, { 0, -0.15f, 0 } };
static const float BODY = 0.1f;

static SpringRig rig_of() { return spring_rig(SKELETON, [](int joint) { return joint == 0 ? BODY : 0.0f; }); }

// Walks along z for a second, then stands. Towards -z the strand lags into the back.
struct Run { SpringState state; float deepest = 1e9f; };
static Run walk(int moving, int standing, float speed = -2.0f) {
    const SpringRig rig = rig_of();
    const Pose pose = rest_pose(OFFSETS);
    Run run;
    Root root;
    for (int i = 0; i < moving + standing; ++i) {
        if (i < moving) root.position.z += speed * DT;
        spring_step(rig, SKELETON, pose, root, DT, &run.state);
        for (size_t k = 1; k < run.state.tail.size(); ++k) {
            const dai_vec3 t = run.state.tail[k];
            if (t.y < 1.5f && t.y > 1.0f)
                run.deepest = std::min(run.deepest, std::hypot(t.x - root.position.x, t.z - root.position.z));
        }
    }
    return run;
}

static void test_chains() {
    const SpringRig rig = rig_of();
    CHECK(rig.chains.size() == 1 && rig.chains[0].joints.size() == 3, "one chain of three joints, got %zu", rig.chains.size());
    CHECK(rig.capsules.size() == 1, "one capsule, got %zu", rig.capsules.size());
}

static void test_swings_and_rests() {
    const Run moving = walk(60, 0, 2.0f), still = walk(60, 600, 2.0f);
    const float root_z = 2.0f * DT * 60;
    CHECK(moving.state.tail[2].z - root_z < -0.14f - 0.03f, "the tip lags behind, z %.3f", moving.state.tail[2].z - root_z);
    CHECK(std::fabs(still.state.tail[2].z - root_z + 0.14f) < 0.03f, "back at rest, z %.3f", still.state.tail[2].z - root_z);
    CHECK(length(sub(still.state.tail[2], still.state.before[2])) < 1e-4f, "no motion left");
}

static void test_stays_out_of_the_body() {
    const Run run = walk(60, 120);
    CHECK(run.deepest > BODY - 0.005f, "a tail came %.3f m close to a spine of radius %.2f", run.deepest, BODY);
}

static void test_repeats() {
    const Run a = walk(90, 30), b = walk(90, 30);
    CHECK(a.state.tail.size() == b.state.tail.size() &&
              !std::memcmp(a.state.tail.data(), b.state.tail.data(), a.state.tail.size() * sizeof(dai_vec3)) &&
              !std::memcmp(a.state.turn.data(), b.state.turn.data(), a.state.turn.size() * sizeof(dai_quat)),
          "the same run gave another swing");
}

static void test_blow() {
    const SpringRig rig = rig_of();
    const Pose pose = rest_pose(OFFSETS);
    SpringState state;
    spring_step(rig, SKELETON, pose, Root{}, DT, &state);
    const dai_vec3 was = state.tail[2];
    spring_push(&state, { 3, 0, 0 }, DT);
    spring_step(rig, SKELETON, pose, Root{}, DT, &state);
    CHECK(state.tail[2].x - was.x > 0.02f, "a blow moves the strand, %.3f", state.tail[2].x - was.x);
}

static void test_inertialization() {
    CHECK(std::fabs(decayed(1, 0, 0, 0.3f) - 1) < 1e-6f, "starts at the offset");
    CHECK(decayed(1, 0, 0.3f, 0.3f) == 0, "ends at none");
    CHECK(std::fabs(decayed(1, -2, DT, 0.3f) - (1 - 2 * DT)) < 0.01f, "keeps the speed: %.4f", decayed(1, -2, DT, 0.3f));
    float last = 1;
    for (float t = 0; t < 0.3f; t += 0.01f) {
        const float x = decayed(1, 0, t, 0.3f);
        CHECK(x <= last + 1e-5f && x >= -1e-5f, "no overshoot at %.2f: %f", t, x);
        last = x;
    }
    Switch at;
    at.from = at.from_before = rest_pose({ { 0.2f, 0, 0 } });
    at.to = at.to_before = rest_pose({ { 0, 0, 0 } });
    at.to.set_rotation(0, { 0, 0, std::sin(0.4f), std::cos(0.4f) });
    at.to_before = at.to;
    at.step = DT;
    Pose shown = at.to;
    inertialize(at, 0, 0.3f, &shown);
    CHECK(std::fabs(shown.trs[0] - 0.2f) < 1e-5f && std::fabs(shown.trs[5]) < 1e-5f, "at the switch nothing jumps");
}

static void test_lean() {
    LeanState lean;
    Root root;
    float speed = 0;
    for (int i = 0; i < 30; ++i) {
        speed += 4 * DT;
        root.position.z += speed * DT;
        lean_step(root, DT, &lean);
    }
    CHECK(lean.pitch > 0.03f, "leans into speeding up, %.3f", lean.pitch);
    for (int i = 0; i < 180; ++i) {
        root.position.z += speed * DT;
        lean_step(root, DT, &lean);
    }
    CHECK(std::fabs(lean.pitch) < 0.01f, "upright at a steady pace, %.3f", lean.pitch);
}

int main() {
    test_chains();
    test_swings_and_rests();
    test_stays_out_of_the_body();
    test_repeats();
    test_blow();
    test_inertialization();
    test_lean();
    std::printf(failures ? "%d FAILED\n" : "secondary motion: all passed\n", failures);
    return failures ? 1 : 0;
}
