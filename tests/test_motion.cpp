// Library motions on figures of different builds, the search and the lips.
// Links only libdaidalos_model.a.

#include "motion/lips/lips.hpp"
#include "motion/joints.hpp"
#include "motion/names.hpp"
#include "motion/retarget.hpp"
#include "motion/search.hpp"
#include "motion/store.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace daimotion;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const double kSlideLimitCm = 1.0, kSinkLimitCm = 1.0, kSeamLimitCm = 1.0;

/* A biped in an A pose, `height` metres tall, shoulders `half` metres off the middle. */
Rig figure(double height, double half) {
    const double k = height / 1.8;
    Rig rig;
    auto add = [&](const char *name, int parent, double x, double y, double z) {
        rig.nodes.push_back({ name, parent, v3(x, y * k, z * k), Quat{}, 0.06 * k, 1 });
        return static_cast<int>(rig.nodes.size()) - 1;
    };
    const int hips = add("hips", -1, 0, 0.98, 0);
    const int spine = add("spine", hips, 0, 1.10, 0);
    const int chest = add("chest", spine, 0, 1.28, 0);
    const int neck = add("neck", chest, 0, 1.52, 0);
    add("head", neck, 0, 1.62, 0);
    for (int s = 1; s >= -1; s -= 2) {
        const std::string e = s > 0 ? "_l" : "_r";
        const int shoulder = add(("shoulder" + e).c_str(), chest, s * half, 1.44, 0);
        const int elbow = add(("elbow" + e).c_str(), shoulder, s * (half + 0.17 * k), 1.18, 0);
        add(("wrist" + e).c_str(), elbow, s * (half + 0.32 * k), 0.94, 0);
        const int thigh = add(("thigh" + e).c_str(), hips, s * 0.10 * k, 0.94, 0);
        const int knee = add(("knee" + e).c_str(), thigh, s * 0.10 * k, 0.51, 0.01);
        const int ankle = add(("ankle" + e).c_str(), knee, s * 0.10 * k, 0.08, 0);
        add(("toe" + e).c_str(), ankle, s * 0.10 * k, 0.02, 0.13);
    }
    return rig;
}

bool same(const Retargeted &a, const Retargeted &b) {
    if (a.tracks.size() != b.tracks.size()) return false;
    for (size_t i = 0; i < a.tracks.size(); ++i)
        if (a.tracks[i].values != b.tracks[i].values) return false;
    return true;
}

void test_one_walk_stands_on_three_figures() {
    Motion walk;
    std::string err;
    CHECK(load_by_name("walk", walk, &err), "%s", err.c_str());
    if (!walk.frames()) return;
    CHECK(walk.loop && walk.speed() > 0, "the walk has to loop and travel");
    const double builds[3][2] = { { 1.55, 0.15 }, { 1.80, 0.19 }, { 2.10, 0.28 } };
    double previous_speed = 0;
    for (const double *b : builds) {
        Rig rig = figure(b[0], b[1]);
        CHECK(finish_rig(rig, &err), "%s", err.c_str());
        Retargeted out, again;
        CHECK(retarget(walk, rig, out, &err) && retarget(walk, rig, again, &err), "%s", err.c_str());
        const Quality &q = out.quality;
        std::printf("  %.2f m: slide %.2f cm, sink %.2f cm, seam %.2f cm, %.2f m/s\n", b[0], q.slide_cm, q.sink_cm,
                    q.loop_jump_cm, std::hypot(out.speed_x, out.speed_z));
        CHECK(q.slide_cm < kSlideLimitCm, "%.2f m slides %.2f cm", b[0], q.slide_cm);
        CHECK(q.sink_cm < kSinkLimitCm, "%.2f m sinks %.2f cm", b[0], q.sink_cm);
        CHECK(q.loop_jump_cm < kSeamLimitCm, "%.2f m jumps %.2f cm at the seam", b[0], q.loop_jump_cm);
        CHECK(std::hypot(out.speed_x, out.speed_z) > previous_speed, "longer legs walk faster");
        previous_speed = std::hypot(out.speed_x, out.speed_z);
        CHECK(same(out, again), "the same input gives other numbers");
    }
}

void test_search_reads_both_languages() {
    const std::vector<Entry> all = library();
    CHECK(all.size() >= 84, "only %zu motions", all.size());
    for (const char *query : { "walk forward", "gehen", "sit down and talk", "Pistole nachladen" }) {
        const std::vector<Entry> found = search(all, query, 3);
        CHECK(!found.empty(), "nothing for '%s'", query);
    }
    CHECK(search(all, "qqqq zzzz", 3).empty(), "nonsense finds something");
}

/* The two meanings of "Leg": SOMA's thigh, Mixamo's shin. */
void test_foreign_legs_are_told_apart() {
    const std::vector<std::string> soma = { "Hips", "LeftLeg", "LeftShin", "LeftFoot" };
    const std::vector<std::string> mixamo = { "Hips", "LeftUpLeg", "LeftLeg", "LeftFoot" };
    for (const std::vector<std::string> &names : { soma, mixamo }) {
        const NameMap map = map_names(names, { -1, 0, 1, 2 });
        CHECK(map.node_of[house_index("thigh_l")] == 1 && map.node_of[house_index("knee_l")] == 2,
              "thigh and knee of %s / %s", names[1].c_str(), names[2].c_str());
    }
}

int loudest(const std::array<float, lips::kShapes> &w) {
    int best = 0;
    for (int i = 1; i < lips::kShapes; ++i)
        if (w[i] > w[best]) best = i;
    return best;
}

void test_lips_follow_the_sounds() {
    lips::Sound tone;
    tone.rate = 16000;
    for (int i = 0; i < 16000; ++i) tone.samples.push_back(i < 8000 ? 0.0f : 0.5f * std::sin(i * 0.2f));
    const lips::Track track = lips::track_of(tone, { { 0, 0.5, "" }, { 0.5, 1.0, "a:" } });
    CHECK(track.jaw.size() == track.shapes.size() && track.jaw.size() >= 30, "a second is about 30 pictures");
    if (track.jaw.size() < 30) return;
    CHECK(std::string(lips::kShapeNames[loudest(track.shapes[5])]) == "viseme_sil", "silence is viseme_sil");
    CHECK(std::string(lips::kShapeNames[loudest(track.shapes[23])]) == "viseme_aa", "a: is viseme_aa");
    CHECK(track.jaw[23] > track.jaw[5] + 0.2f, "the jaw opens for the vowel");
}

} // namespace

int main() {
    test_one_walk_stands_on_three_figures();
    test_search_reads_both_languages();
    test_foreign_legs_are_told_apart();
    test_lips_follow_the_sounds();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
