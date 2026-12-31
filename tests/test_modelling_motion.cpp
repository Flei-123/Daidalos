// How modelled parts move: wings that stay on their arm, parts that follow the
// skin they touch, and clips made of poses that repeat. Links only
// libdaidalos_model.a.

#include "figure/spline.hpp"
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

/* On a coarse limb every round carries weights a whole triangle further. */
void test_a_part_says_how_far_its_weights_run() {
    const auto pull_of_the_arm = [](const char *soften) {
        daijson::Document doc;
        Recipe recipe;
        std::vector<Piece> pieces;
        Model out;
        std::string err;
        double most = -1;
        if (!parse(doc, std::string("{") + kWing + R"(,"materials":{"m":{"gradient":[[1,1,1]]}},"parts":[{"name":"limb","material":"m",
            "bind":["arm_l","elbow_l"],)" + soften + R"("shape":{"type":"sdf","cell":0.05,"nodes":[
                {"shape":"capsule","a":"arm_l","b":"elbow_l","radius":0.05},{"shape":"capsule","a":"elbow_l","b":"wrist_l","radius":0.05}]}}]})")) return most;
        const bool ok = read_recipe(*doc.root(), "", recipe, &err) && build_pieces(recipe, pieces, &err) && assemble(recipe, pieces, out, &err);
        CHECK(ok, "%s", err.c_str());
        if (!ok) return most;
        const TriMesh &m = out.surfaces[0].mesh;
        for (size_t i = 0; i < m.pos.size(); ++i)
            if (m.pos[i].x > 1.1) most = std::fmax(most, weight_of(m.skin[i], recipe.skeleton.find("arm_l")));
        return most;
    };
    const double usual = pull_of_the_arm(""), tight = pull_of_the_arm(R"("soften":1,)");
    CHECK(tight >= 0 && tight < 0.5 * usual, "the upper arm pulls the forearm with %.4f, with one round %.4f", usual, tight);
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

void test_a_tuft_moves_as_a_whole() {
    TriMesh tufts;
    for (int i = 0; i < 8; ++i) tufts.pos.push_back(v3(i, i % 2, 0));
    tufts.idx = { 2, 1, 0, 1, 2, 3, 4, 5, 6, 7, 6, 5 };
    bind_rigid(tufts, 0);
    for (int i = 0; i < 8; ++i) tufts.skin[i].joint[0] = static_cast<uint8_t>(i);
    stiffen_bodies(tufts);
    for (int i = 0; i < 8; ++i)
        CHECK(tufts.skin[i].joint[0] == (i < 4 ? 0 : 4), "vertex %d follows joint %d", i, tufts.skin[i].joint[0]);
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

const Track *move_of(const Model &m, const char *joint) {
    const int index = m.skeleton.find(joint);
    for (const Track &t : m.clips[0].tracks)
        if (t.joint == index && !t.rotation) return &t;
    return nullptr;
}

/* The skeleton's own joints, so that a wrong offset cannot hide in the rest position. */
void test_a_joint_moves_through_poses() {
    Model m;
    std::string err;
    CHECK(model(R"({"name":"lift","duration":1,"tracks":[
        {"joint":"elbow_l","move":{"cycle":[[0,0,0,0],[0.5,0.1,0.2,-0.3]]}}]})", m, &err), "%s", err.c_str());
    if (m.clips.empty()) return;
    const Track *left = move_of(m, "elbow_l"), *right = move_of(m, "elbow_r");
    CHECK(left && right, "a track is missing");
    if (!left || !right) return;
    const size_t half = left->times.size() / 2;
    const float *there = &left->values[half * 3], *twin = &right->values[half * 3];
    CHECK(std::fabs(left->values[0] - 0.8f) < 1e-5 && std::fabs(left->values[1] - 0.5f) < 1e-5, "it does not start at rest");
    CHECK(std::fabs(there[0] - 0.9f) < 1e-5 && std::fabs(there[1] - 0.7f) < 1e-5 && std::fabs(there[2] + 0.3f) < 1e-5,
          "half way it is at %.3f %.3f %.3f", there[0], there[1], there[2]);
    CHECK(std::fabs(twin[0] + there[0]) < 1e-5 && std::fabs(twin[1] - there[1]) < 1e-5, "the twin is no mirror image");
}

/* What is written for the right hand belongs to the right hand. */
void test_a_right_track_stays_on_its_side() {
    Model m;
    std::string err;
    CHECK(model(R"({"name":"talk","duration":1,"tracks":[{"joint":"arm_r","wave":{"axis":[0,0,1],"degrees":30}}]})", m, &err), "%s", err.c_str());
    if (m.clips.empty()) return;
    CHECK(track_of(m, m.clips[0], "arm_r") && !track_of(m, m.clips[0], "arm_l"), "the left arm moves with the right one");
}

/* A larger copy of a figure: skin, bones and steps grow together. */
/* A fall ends where it ends: keys are not joined back to the first pose. */
void test_a_joint_moves_once() {
    Model m;
    std::string err;
    CHECK(model(R"({"name":"c","duration":2,"tracks":[{"joint":"arm_l","move":{"keys":[[0,0,0,0],[1.5,0.1,-0.4,0]]}}]})", m, &err), "%s", err.c_str());
    const Track *left = move_of(m, "arm_l"), *right = move_of(m, "arm_r");
    CHECK(left && right && left->times.size() == 2 && right->times.size() == 2, "wrong number of keys");
    if (!left || !right) return;
    CHECK(std::fabs(left->values[4] - left->values[1] + 0.4) < 1e-5, "the arm did not stay down");
    CHECK(std::fabs(right->values[3] - right->values[0] + 0.1) < 1e-5, "the twin is not mirrored");
}

void test_a_scaled_model_keeps_its_proportions() {
    const std::string recipe = std::string(kWing) + R"(,"materials":{"m":{"gradient":[[1,1,1]]}},"lods":[0.5],
        "parts":[{"name":"body","material":"m","shape":{"type":"body"}}],
        "clips":[{"name":"c","duration":1,"tracks":[{"joint":"elbow_l","move":{"cycle":[[0,0,0,0],[0.5,0,0.2,0]]}},
            {"joint":"root","move":{"cycle":[[0,0,0,0],[0.5,0.1,0,0]]}}]}]})";
    daijson::Document small_doc, large_doc;
    Model small, large;
    std::string err;
    if (!parse(small_doc, "{" + recipe) || !parse(large_doc, "{\"scale\":2,\"raise\":0.5," + recipe)) return;
    CHECK(build_model(*small_doc.root(), "", small, &err) && build_model(*large_doc.root(), "", large, &err), "%s", err.c_str());
    if (small.surfaces.empty() || large.surfaces.empty()) return;
    const auto twice = [](const TriMesh &a, const TriMesh &b) {
        return a.pos.size() == b.pos.size() && length(sub(mul(add(a.pos.back(), v3(0, 0.5, 0)), 2), b.pos.back())) < 1e-9;
    };
    CHECK(twice(small.surfaces[0].mesh, large.surfaces[0].mesh), "the skin did not grow");
    CHECK(twice(small.lods[0].surfaces[0].mesh, large.lods[0].surfaces[0].mesh), "its coarser level did not grow");
    CHECK(std::fabs(large.skeleton.joints[1].pos.y - 2 * (small.skeleton.joints[1].pos.y + 0.5)) < 1e-9, "the bones did not grow");
    const Track *a = move_of(small, "elbow_l"), *b = move_of(large, "elbow_l");
    CHECK(a && b && std::fabs(2 * a->values[1] - b->values[1]) < 1e-5, "the motion did not grow");
    a = move_of(small, "root"), b = move_of(large, "root");
    CHECK(a && b && std::fabs(2 * (a->values[1] + 0.5) - b->values[1]) < 1e-5, "the first joint falls back in motion");
}

const char *kTail = R"({"skeleton":[{"name":"hip","pos":[0,1,0]},
    {"chain":"tail","parent":"hip","pos":[0,1,-0.2],"to":[0,1,-1.2],"joints":11}],
    "materials":{"m":{"gradient":[[1,1,1]]}},"parts":[{"name":"a","material":"m","shape":{"type":"loft","path":["tail*"],"radius":0.05}}],
    "clips":[{"name":"swing","duration":2,"tracks":[)";

/* Where the chain's joints are at a key, by the rotations of the tracks alone. */
std::vector<dai_vec3> tail_at(const Model &m, size_t key) {
    dai_quat q{ 0, 0, 0, 1 };
    std::vector<dai_vec3> out{ { 0, 1, -0.2f } };
    for (int i = 0; i < 10; ++i) {
        const Track *t = track_of(m, m.clips[0], ("tail" + std::to_string(i)).c_str());
        if (!t) return {};
        const float *v = &t->values[key * 4];
        q = daimath::qmul(q, { v[0], v[1], v[2], v[3] });
        out.push_back(daifigure::add(out.back(), daimath::rotate(q, { 0, 0, -0.1f })));
    }
    return out;
}

void test_a_chain_moves_along_a_curve() {
    daijson::Document doc;
    Model m;
    std::string err;
    if (!parse(doc, std::string(kTail) + R"({"spline":"tail","cycle":[
        [0,[0,1,-0.7],[0.5,1.2,-0.9]],[0.5,[0,1,-0.7],[-0.5,1.2,-0.9]]]}]}]})")) return;
    CHECK(build_model(*doc.root(), "", m, &err), "%s", err.c_str());
    if (m.clips.empty()) return;
    const Track *first = track_of(m, m.clips[0], "tail0");
    CHECK(first && first->times.size() == 49 && !track_of(m, m.clips[0], "tail10"), "wrong tracks");
    if (!first) return;
    const std::vector<dai_vec3> start = tail_at(m, 0), half = tail_at(m, 24), end = tail_at(m, 48);
    const auto curve = daifigure::spline_through({ 0, 1, -0.2f }, { 0, 0, -1 }, { { 0, 1, -0.7f }, { 0.5f, 1.2f, -0.9f } });
    double off = 0;
    for (const dai_vec3 &p : start) {
        double nearest = 1e9;
        for (const dai_vec3 &c : curve) nearest = std::min(nearest, double(daifigure::length(daifigure::sub(p, c))));
        off = std::max(off, nearest);
    }
    CHECK(off < 0.02, "a joint is %.3f m off the curve", off);
    CHECK(half.back().x < -0.3f && std::fabs(half.back().x + start.back().x) < 1e-3f, "it does not swing over: %.3f", half.back().x);
    CHECK(daifigure::length(daifigure::sub(start.back(), end.back())) < 1e-4f, "the cycle does not close");
}

void test_a_broken_spline_is_refused() {
    const char *tracks[] = {
        R"({"spline":"tail"})",
        R"({"spline":"nobody","keys":[[0,[0,1,-1]]]})",
        R"({"spline":"tail","keys":[[0,[0,1,-1]],[1,[0,1,-1],[0,1,-2]]]})",
        R"({"spline":"tail","keys":[[1,[0,1,-1]],[0.5,[0,1,-1]]]})",
        R"({"spline":"tail","keys":[[3,[0,1,-1]]]})",
        R"({"spline":"tail","cycle":[[1,[0,1,-1]]]})",
        R"({"spline":"tail","keys":[[0,"tail3"]]})",
    };
    for (const char *track : tracks) {
        daijson::Document doc;
        Model m;
        std::string err;
        if (!parse(doc, std::string(kTail) + track + "]}]}")) return;
        CHECK(!build_model(*doc.root(), "", m, &err) && !err.empty(), "accepted %s", track);
    }
}

void test_broken_motion_is_refused() {
    const char *clips[] = {
        R"({"name":"c","tracks":[{"joint":"arm_l","cycle":[[0,1,0,0]]}]})",
        R"({"name":"c","tracks":[{"joint":"arm_l","move":{"cycle":[[0,1,0,0]]}}]})",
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
    test_a_part_says_how_far_its_weights_run();
    test_parts_follow_the_skin_they_touch();
    test_a_tuft_moves_as_a_whole();
    test_a_cycle_of_steps();
    test_a_joint_moves_through_poses();
    test_a_joint_moves_once();
    test_a_right_track_stays_on_its_side();
    test_a_scaled_model_keeps_its_proportions();
    test_a_chain_moves_along_a_curve();
    test_a_broken_spline_is_refused();
    test_broken_motion_is_refused();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
