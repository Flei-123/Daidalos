// How modelled parts move: wings that stay on their arm, parts that follow the
// skin they touch, and clips made of poses that repeat. Links only
// libdaidalos_model.a.

#include "modelling/asset.hpp"
#include "modelling/shapes.hpp"
#include "modelling/skin.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const char *kWing = R"("skeleton":[
  { "name": "root", "pos": [0, 1, 0], "radius": 0.2 },
  { "name": "arm_l", "parent": "root", "pos": [0.2, 1, 0], "radius": 0.08 },
  { "name": "elbow_l", "parent": "arm_l", "pos": [1, 1.5, 0], "radius": 0.06 },
  { "name": "wrist_l", "parent": "elbow_l", "pos": [2, 1.4, 0.2], "radius": 0.05 },
  { "name": "tip_l", "parent": "wrist_l", "pos": [2.2, 1.3, -1], "radius": 0.02 }])";

bool parse(daijson::Document &doc, const std::string &text) {
    std::string err;
    const bool ok = doc.parse(text.c_str(), text.size(), &err);
    CHECK(ok, "test JSON does not parse: %s", err.c_str());
    return ok;
}

double weight_of(const Weights &w, int joint) {
    double sum = 0;
    for (int k = 0; k < 4; ++k)
        if (w.joint[k] == joint) sum += w.weight[k];
    return sum;
}

/* The root edge of a panel runs through the elbow instead of cutting across. */
void test_a_wing_follows_its_bent_arm() {
    daijson::Document doc;
    Skeleton sk;
    TriMesh wing;
    std::string err;
    if (!parse(doc, std::string("{") + kWing + R"(,"shape":{"type":"membrane","columns":18,"sag":0,
        "ribs":[["wrist_l","tip_l"],["arm_l",[0.2,1,-1]]],"fronts":[["wrist_l","elbow_l","arm_l"]]}})")) return;
    CHECK(read_skeleton(*doc.root()->get("skeleton"), sk, &err), "%s", err.c_str());
    CHECK(build_shape(*doc.root()->get("shape"), ShapeContext{ sk }, wing, &err), "%s", err.c_str());
    if (wing.empty()) return;
    CHECK(check_mesh(wing).clean(), "the bent panel is not closed");
    const V3 elbow = sk.joints[sk.find("elbow_l")].pos;
    double nearest = 1e30;
    for (V3 p : wing.pos) nearest = std::fmin(nearest, length(sub(p, elbow)));
    CHECK(nearest < 0.06, "the panel passes the elbow at %.3f m", nearest);
}

void test_parts_follow_the_skin_they_touch() {
    TriMesh leader, part;
    leader.pos = { v3(0, 0, 0), v3(1, 0, 0), v3(0, 1, 0) };
    leader.idx = { 0, 1, 2 };
    bind_rigid(leader, 1);
    leader.skin[1].joint[0] = 2;
    part.pos = { v3(0, 0, 0.01), v3(0.5, 0, 0.01), v3(0, 0, 0.5) };
    part.idx = { 0, 1, 2 };
    bind_rigid(part, 3);
    follow_skin(part, leader, 0.1);
    CHECK(weight_of(part.skin[0], 1) > 0.999, "a touching vertex kept its own joint");
    CHECK(std::fabs(weight_of(part.skin[1], 1) - 0.5) < 1e-3 && std::fabs(weight_of(part.skin[1], 2) - 0.5) < 1e-3,
          "half way between two joints the weights are %.3f and %.3f", weight_of(part.skin[1], 1), weight_of(part.skin[1], 2));
    CHECK(weight_of(part.skin[2], 3) > 0.999, "a vertex out of reach was pulled along");
}

bool model(const std::string &clip, Model &out, std::string *err) {
    static daijson::Document doc;
    return parse(doc, std::string("{") + kWing + R"(,"materials":{"m":{"gradient":[[1,1,1]]}},
        "parts":[{"name":"body","material":"m","shape":{"type":"body"}}],"clips":[)" + clip + "]}") &&
           build_model(*doc.root(), "", out, err);
}

/* Degrees about x of a key; the test only ever turns about x. */
double degrees_at(const Track &t, size_t key) {
    return 2 * std::atan2(t.values[key * 4], t.values[key * 4 + 3]) * 57.29577951308232;
}

const Track *track_of(const Model &m, const Clip &clip, const char *joint) {
    const int index = m.skeleton.find(joint);
    for (const Track &t : clip.tracks)
        if (t.joint == index && t.rotation) return &t;
    return nullptr;
}

void test_a_cycle_of_steps() {
    Model m;
    std::string err;
    CHECK(model(R"({"name":"walk","duration":2,"twin_phase":0.5,"tracks":[
        {"joint":"arm_l","cycle":[[0,20,0,0],[0.25,0,0,0],[0.5,-10,0,0],[0.75,0,0,0]]}]})", m, &err), "%s", err.c_str());
    if (m.clips.empty()) return;
    const Track *left = track_of(m, m.clips[0], "arm_l"), *right = track_of(m, m.clips[0], "arm_r");
    CHECK(left && right, "a track is missing");
    if (!left || !right) return;
    const size_t last = left->times.size() - 1;
    CHECK(std::fabs(degrees_at(*left, 0) - 20) < 0.01, "the first pose is %.2f degrees", degrees_at(*left, 0));
    CHECK(std::fabs(degrees_at(*left, last) - 20) < 0.01, "the cycle does not close: %.2f degrees", degrees_at(*left, last));
    CHECK(std::fabs(degrees_at(*left, last / 2) + 10) < 0.01, "half way it is %.2f degrees", degrees_at(*left, last / 2));
    CHECK(std::fabs(degrees_at(*right, 0) + 10) < 0.01, "the twin does not run half a clip ahead: %.2f", degrees_at(*right, 0));
    double jump = 0;
    for (size_t i = 1; i <= last; ++i) jump = std::fmax(jump, std::fabs(degrees_at(*left, i) - degrees_at(*left, i - 1)));
    CHECK(jump < 5, "between two keys it jumps %.2f degrees", jump);
}

void test_broken_motion_is_refused() {
    const char *clips[] = {
        R"({"name":"c","tracks":[{"joint":"arm_l","cycle":[[0,1,0,0]]}]})",
        R"({"name":"c","tracks":[{"joint":"arm_l","cycle":[[0.5,1,0,0],[0.2,1,0,0]]}]})",
        R"({"name":"c","tracks":[{"joint":"arm_l","cycle":[[0,1,0,0],[1,1,0,0]]}]})",
    };
    for (const char *clip : clips) {
        Model m;
        std::string err;
        CHECK(!model(clip, m, &err) && !err.empty(), "accepted %s", clip);
    }
    daijson::Document doc;
    Model m;
    std::string err;
    if (!parse(doc, std::string("{") + kWing + R"(,"materials":{"m":{}},"parts":[
        {"name":"a","material":"m","follow":["nobody"],"shape":{"type":"box"}}],"bake":{"size":64,"ao_rays":0}})")) return;
    CHECK(!build_model(*doc.root(), "", m, &err) && !err.empty(), "a part follows a part that does not exist");
}

} // namespace

int main() {
    test_a_wing_follows_its_bent_arm();
    test_parts_follow_the_skin_they_touch();
    test_a_cycle_of_steps();
    test_broken_motion_is_refused();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
