// Daidalos - the shapes of slime (src/game/slime/slime_shape.hpp).
//
//   [1] a column stays inside its pipe, reaches its level and touches the glass in places
//   [2] the same spec gives the same triangles; travel and time change them, nothing else does
//   [3] runs come down the wall with the level and drops fall below it
//   [4] closed skins: every normal has length 1, every triangle exists

#include "game/slime/slime_shape.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace daigame;

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

SlimeSpec some_spec() {
    SlimeSpec s;
    s.width = 1;
    s.height = 3;
    s.level = 0.5f;
    s.travel = 1.7f;
    s.seconds = 11;
    return s;
}

bool same(const MeshData &a, const MeshData &b) {
    return a.vertices.size() == b.vertices.size() && a.indices == b.indices &&
           !std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(dai_vertex));
}

void test_pipe() {
    std::printf("[1] a column in a pipe\n");
    const SlimeSpec s = some_spec();
    const MeshData m = slime_in_pipe(s);
    float widest = 0, highest = 0, thinnest = 1;
    for (const dai_vertex &v : m.vertices) {
        const float r = std::hypot(v.position.x, v.position.z);
        widest = std::max(widest, r);
        highest = std::max(highest, v.position.y);
        if (v.position.y > 0.2f && v.position.y < 1.0f) thinnest = std::min(thinnest, r);
    }
    CHECK(widest < 0.52f, "it stands %g m out of a pipe of 0.5 m", widest);
    CHECK(widest > 0.49f, "it does not touch the glass: %g", widest);
    CHECK(thinnest < 0.47f, "it is pressed flat everywhere: %g", thinnest);
    CHECK(highest > 1.45f && highest < 2.1f, "half full it reaches %g of 3 m", highest);
    SlimeSpec empty = s;
    empty.level = 0;
    CHECK(slime_in_pipe(empty).vertices.empty(), "an empty pipe has slime in it");
}

void test_motion() {
    std::printf("[2] motion\n");
    const SlimeSpec s = some_spec();
    CHECK(same(slime_in_pipe(s), slime_in_pipe(s)), "the same spec, another shape");
    SlimeSpec later = s, further = s, still = s;
    later.seconds += 0.5f;
    further.travel += 0.05f;
    CHECK(!same(slime_in_pipe(s), slime_in_pipe(later)), "the bubbles stand still");
    CHECK(!same(slime_in_pipe(s), slime_in_pipe(further)), "it does not move with its travel");
    still.bubbles = 0;
    later = still;
    later.seconds += 0.5f;
    later.level = still.level = 1;
    CHECK(same(slime_in_pipe(still), slime_in_pipe(later)), "a full pipe without bubbles moves by itself");
}

void test_wall() {
    std::printf("[3] on a wall\n");
    SlimeSpec s = some_spec();
    s.width = 2;
    auto lowest = [](const MeshData &m) {
        float y = 1e9f;
        for (const dai_vertex &v : m.vertices) y = std::min(y, v.position.y);
        return y;
    };
    s.level = 0.2f;
    const float a_little = lowest(slime_on_wall(s));
    s.level = 0.6f;
    const float more = lowest(slime_on_wall(s));
    CHECK(a_little > 1.5f && more < a_little - 0.5f && more >= -0.01f, "the runs end at %g and %g", a_little, more);
    s.level = 1;
    float fallen = 0;
    for (int i = 0; i < 40; ++i) {
        s.seconds = 0.13f * i;
        fallen = std::min(fallen, lowest(slime_on_wall(s)));
    }
    CHECK(fallen < -0.5f && fallen > -s.fall - 0.4f, "drops fall to %g", fallen);
}

void check_skin(const MeshData &m, const char *what) {
    int bad_normals = 0, bad_indices = 0;
    for (const dai_vertex &v : m.vertices) {
        const float length = std::sqrt(v.normal.x * v.normal.x + v.normal.y * v.normal.y + v.normal.z * v.normal.z);
        bad_normals += !(std::fabs(length - 1) < 1e-3f);
    }
    for (uint32_t i : m.indices) bad_indices += i >= m.vertices.size();
    CHECK(!bad_normals && !bad_indices && m.indices.size() % 3 == 0, "%s: %d normals, %d indices", what, bad_normals, bad_indices);
}

}  // namespace

int main() {
    test_pipe();
    test_motion();
    test_wall();
    std::printf("[4] skins\n");
    check_skin(slime_in_pipe(some_spec()), "pipe");
    check_skin(slime_on_wall(some_spec()), "wall");
    std::printf("slime: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
