// The way of sound around obstacles, without an engine: boxes and a ray against them.
//
//   ./build/test_sound_path

#include "game/sound_path.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace daigame;

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, ...) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

namespace {

struct Box { dai_vec3 low, high; };
using Boxes = std::vector<Box>;

const dai_vec3 EAR{ 0, 1.6f, 0 }, SOURCE{ 0, 1.6f, -8 };
const float FAR = 50;

// Metres to the box, negative for a miss. Like the engine's rays blind to a box they begin in.
float hit_box(const Box &box, dai_vec3 from, dai_vec3 to) {
    const float a[3] = { from.x, from.y, from.z }, b[3] = { to.x, to.y, to.z };
    const float low[3] = { box.low.x, box.low.y, box.low.z }, high[3] = { box.high.x, box.high.y, box.high.z };
    float enter = 0, leave = 1;
    for (int i = 0; i < 3; ++i) {
        const float d = b[i] - a[i];
        if (std::fabs(d) < 1e-6f) {
            if (a[i] < low[i] || a[i] > high[i]) return -1;
            continue;
        }
        const float t0 = (low[i] - a[i]) / d, t1 = (high[i] - a[i]) / d;
        enter = std::max(enter, std::min(t0, t1));
        leave = std::min(leave, std::max(t0, t1));
    }
    if (enter > leave || enter <= 0) return -1;
    return enter * std::hypot(std::hypot(b[0] - a[0], b[1] - a[1]), b[2] - a[2]);
}

FirstHit among(const Boxes &boxes) {
    return [boxes](dai_vec3 from, dai_vec3 to) {
        float first = -1;
        for (const Box &box : boxes) {
            const float hit = hit_box(box, from, to);
            if (hit >= 0 && (first < 0 || hit < first)) first = hit;
        }
        return first;
    };
}

float muffled(const Boxes &boxes) {
    SoundPath path;
    search_sound_path(&path, EAR, SOURCE, among(boxes), 1000);
    CHECK(path.next == 0, "the search does not end");
    return path.muffled;
}

Box post(float half) { return { { -half, 0, -4 - half }, { half, 5, -4 + half } }; }

// A wall across the way with an opening from `left` to `right`.
Boxes wall(float left, float right) {
    return { { { -FAR, -FAR, -4.1f }, { left, FAR, -3.9f } }, { { right, -FAR, -4.1f }, { FAR, FAR, -3.9f } },
             { { left, 2.1f, -4.1f }, { right, FAR, -3.9f } }, { { -FAR, -1, -FAR }, { FAR, 0, FAR } } };
}

void test_obstacles() {
    const float pole = muffled({ post(0.05f) }), pillar = muffled({ post(0.3f) }), hut = muffled({ post(1.4f) });
    CHECK(muffled({}) == 0, "an open way is muffled");
    CHECK(pole < 0.02f, "a pole is heard: %.3f", pole);
    CHECK(pillar > pole && pillar < 0.15f, "a pillar: %.3f", pillar);
    CHECK(hut > pillar && hut < 0.6f, "a hut: %.3f after a pillar of %.3f", hut, pillar);
}

void test_walls() {
    const float beside = muffled(wall(0.5f, 1.5f)), far = muffled(wall(2.5f, 3.5f)), closed = muffled(wall(0, 0));
    CHECK(closed == 1, "a closed wall lets sound through: %.3f", closed);
    CHECK(beside < 0.25f, "an open door beside the line: %.3f", beside);
    CHECK(far > beside && far < 0.75f, "an open door farther off: %.3f", far);
}

void test_spread_over_ticks() {
    const FirstHit hit = among(wall(2.5f, 3.5f));
    SoundPath whole, parts;
    search_sound_path(&whole, EAR, SOURCE, hit, 1000);
    int most = 0, ticks = 0;
    do most = std::max(most, search_sound_path(&parts, EAR, SOURCE, hit, 6)); while (parts.next && ++ticks < 100);
    CHECK(parts.muffled == whole.muffled, "in parts %.3f, at once %.3f", parts.muffled, whole.muffled);
    CHECK(ticks > 1 && most <= 7, "%d ticks with up to %d rays", ticks, most);
}

} // namespace

int main() {
    test_obstacles();
    test_walls();
    test_spread_over_ticks();
    std::printf("%s: %d checks, %d failures\n", g_fail ? "FAIL" : "ok", g_pass + g_fail, g_fail);
    return g_fail ? 1 : 0;
}
