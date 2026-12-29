// Faces: what blinks and when, where a figure looks, and that a shape of a .glb arrives
// on the screen, on a rigid mesh and on one with joints, with its shadow.

#include "dai_gltf.h"
#include "dai_gltf_scene.hpp"
#include "dai_morph.h"
#include "dai_render.h"
#include "face/play.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const uint32_t SIZE = 96;

void test_life() {
    for (uint32_t seed : { 0u, 7u, 1234u }) {
        double last = -1, shortest = 99, longest = 0;
        bool closed = false;
        for (int i = 0; i < 120 * 100; ++i) {
            const double t = i / 100.0;
            const bool now = daiface::life_at(seed, t).blink > 0.5f;
            if (now && !closed) {
                if (last >= 0 && t - last > 0.6) { shortest = std::min(shortest, t - last); longest = std::max(longest, t - last); }
                last = t;
            }
            closed = now;
        }
        CHECK(shortest >= 1.6 && longest <= 6.3 && longest > 3, "seed %u blinks every %.1f to %.1f s", seed, shortest, longest);
    }
    const daiface::Life a = daiface::life_at(3, 17.25), b = daiface::life_at(3, 17.25), c = daiface::life_at(4, 17.25);
    CHECK(a.breath == b.breath && a.eye_yaw == b.eye_yaw && a.head_roll == b.head_roll, "the same moment looks the same");
    CHECK(a.eye_yaw != c.eye_yaw && a.breath != c.breath, "two people do not move alike");
}

void test_expressions() {
    for (const std::string &name : daiface::expression_names()) {
        daiface::Channels c{};
        CHECK(daiface::add_expression(name, 1, &c), "%s", name.c_str());
        float most = 0;
        for (float v : c) most = std::max(most, v);
        CHECK(most > 0.3f && most <= 1.0f, "%s goes to %.2f", name.c_str(), most);
    }
    daiface::Channels c{};
    CHECK(!daiface::add_expression("hungry", 1, &c), "no such expression");
}

dai_vertex corner(float x, float y) {
    dai_vertex v{};
    v.position = { x, y, 0 };
    v.normal = { 0, 0, 1 };
    return v;
}

struct Face {
    std::vector<dai_vertex> vertices{ corner(-0.5f, -0.5f), corner(0.5f, -0.5f), corner(0.5f, 0), corner(-0.5f, 0) };
    std::vector<uint32_t>   indices{ 0, 1, 2, 0, 2, 3 };
};

int add_joint(daigltf::Scene &s, const char *name, int parent, float y, float z) {
    daigltf::Node n;
    n.name = name;
    n.parent = parent;
    n.translation[1] = y;
    n.translation[2] = z;
    s.nodes.push_back(n);
    return (int)s.nodes.size() - 1;
}

// A sheet whose upper edge "jawOpen" lifts by half a metre; with joints it hangs on a head.
daigltf::Scene face_scene(Face &face, bool joints) {
    daigltf::Scene s;
    daigltf::Material white;
    white.name = "white";
    s.materials.push_back(white);
    daigltf::Primitive p;
    p.vertices = face.vertices.data();
    p.vertex_count = (uint32_t)face.vertices.size();
    p.indices = face.indices.data();
    p.index_count = (uint32_t)face.indices.size();
    p.material = 0;
    p.skinned = joints;
    p.shapes = { { { 2, 3 }, { 0, 0.5f, 0, 0, 0.5f, 0 }, { 0, 0, 0, 0, 0, 0 } }, { { 0 }, { 0, 0, 0.01f }, { 0, 0, 0 } } };
    s.meshes.push_back({ "face", { p }, { "jawOpen", "eyeBlinkLeft" } });
    daigltf::Node node;
    node.name = "face";
    node.mesh = 0;
    if (joints) node.skin = 0;
    s.nodes.push_back(node);
    if (!joints) return s;
    const int neck = add_joint(s, "neck", -1, 0, 0), head = add_joint(s, "head", neck, 0.1f, 0);
    const int left = add_joint(s, "eye_l", head, 0.1f, 0.1f), right = add_joint(s, "eye_r", head, 0.1f, 0.1f);
    daigltf::Skin skin;
    skin.joints = { neck, head, left, right };
    const float down[] = { 0, 0.1f, 0.2f, 0.2f }, back[] = { 0, 0, 0.1f, 0.1f };
    for (int i = 0; i < 4; ++i) {
        const float m[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -down[i], -back[i], 1 };
        skin.inverse_bind.insert(skin.inverse_bind.end(), m, m + 16);
    }
    s.skins.push_back(skin);
    return s;
}

dai_model *load(dai_renderer *r, bool joints) {
    Face face;
    for (dai_vertex &v : face.vertices) { v.joints[0] = 0; v.weights[0] = 1; }
    const std::string path = std::string(std::getenv("TMPDIR") ? std::getenv("TMPDIR") : "/tmp") + "/dai_test_face.glb";
    std::string why;
    CHECK(daigltf::write_glb(path.c_str(), face_scene(face, joints), &why), "%s", why.c_str());
    char err[256] = { 0 };
    dai_model *m = dai_gltf_load(r, path.c_str(), err, sizeof(err));
    CHECK(m, "%s", err);
    std::remove(path.c_str());
    return m;
}

// How many pixels of the upper half are bright: what the open mouth covers.
int lit_above(dai_renderer *r, dai_model *m, float open, bool joints) {
    const float weights[2] = { open, 0 };
    dai_render_faces(r, weights, 2);
    float matrices[16 * 4];
    if (joints) dai_render_joints(r, matrices, dai_model_pose(m, -1, 0, matrices, 4));
    dai_render_instance list[4];
    const uint32_t n = dai_model_instances(m, list, 4, { 0, 0, 0 }, { 0, 0, 0, 1 }, 1);
    for (uint32_t i = 0; i < n; ++i) list[i].face = 1;
    dai_render_frame(r, list, n);
    std::vector<uint8_t> rgba((size_t)SIZE * SIZE * 4);
    CHECK(dai_render_readback(r, rgba.data(), rgba.size()) == DAI_OK, "readback");
    int lit = 0;
    for (size_t i = 0; i < (size_t)SIZE * SIZE / 2; ++i) lit += rgba[i * 4] > 90;
    return lit;
}

void test_shapes_on_screen(dai_renderer *r, bool joints) {
    dai_model *m = load(r, joints);
    if (!m) return;
    CHECK(dai_model_shape_count(m) == 2 && std::string(dai_model_shape_name(m, 0)) == "jawOpen", "the names of the shapes come along");
    const int closed = lit_above(r, m, 0, joints), half = lit_above(r, m, 0.5f, joints), open = lit_above(r, m, 1, joints);
    CHECK(closed < half && half < open && open > (int)(SIZE * SIZE / 16), "%s: closed %d, half %d, open %d pixels",
          joints ? "with joints" : "rigid", closed, half, open);
    CHECK(lit_above(r, m, 0, joints) == closed, "and it closes again");
    dai_model_release(r, m);
}

float yaw_of(const std::vector<float> &trs, int node) { return 2 * std::atan2(trs[(size_t)node * 10 + 4], trs[(size_t)node * 10 + 6]) * 57.29578f; }

// From 45 degrees left to 45 right: `since` seconds after the change.
daiface::Played turning(dai_model *m, float since) {
    daiface::Order order;
    order.life = 0;
    order.gaze = { true, { -1.0f, 0.2f, 1.1f }, 1 };
    order.gaze.before = { { true, { 1.0f, 0.2f, 1.1f }, since } };
    return daiface::play(m, -1, 0, order, 0);
}

void test_gaze_turn(dai_model *m, int neck, int head, int eye) {
    const auto head_of = [&](float since) { const daiface::Played p = turning(m, since); return yaw_of(p.trs, neck) + yaw_of(p.trs, head); };
    float most = 0;
    for (int i = 1; i <= 24; ++i) most = std::max(most, std::fabs(head_of(i / 24.0f) - head_of((i - 1) / 24.0f)));
    CHECK(most > 1 && most < 10, "the head turns at most %.1f degrees a picture", most);
    CHECK(head_of(0) > 25 && head_of(0.8f) < -25, "from the old target to the new: %.0f to %.0f", head_of(0), head_of(0.8f));
    CHECK(yaw_of(turning(m, 0.11f).trs, eye) < -20 && head_of(0.11f) > 0, "the eyes are over before the head");
    CHECK(head_of(0.3f) == head_of(0.3f), "a single picture comes out the same");
}

void test_gaze(dai_renderer *r) {
    dai_model *m = load(r, true);
    if (!m) return;
    const int neck = 1, head = 2, eye = 3;
    daiface::Order order;
    order.life = 0;
    order.gaze = { true, { 1.0f, 0.2f, 1.1f }, 0.3f };         // 45 degrees to its left
    const daiface::Played first = daiface::play(m, -1, 0, order, 0);
    order.gaze.attention = 1;
    const daiface::Played then = daiface::play(m, -1, 0, order, 0);
    const float turned_first = yaw_of(first.trs, neck) + yaw_of(first.trs, head), turned = yaw_of(then.trs, neck) + yaw_of(then.trs, head);
    CHECK(yaw_of(first.trs, eye) > 20 && turned_first < 8, "eyes first: eye %.0f, head %.0f degrees", yaw_of(first.trs, eye), turned_first);
    CHECK(turned > 25 && std::fabs(turned + yaw_of(then.trs, eye) - 45) < 6, "then the head, and together they meet it: %.0f + %.0f", turned, yaw_of(then.trs, eye));

    test_gaze_turn(m, neck, head, eye);
    order.gaze.on = false;
    order.gaze.before.clear();
    order.expression = "surprised";
    const daiface::Played played = daiface::play(m, -1, 0, order, 0);
    CHECK(played.weights.size() == 2 && played.weights[0] > 0.3f && played.weights[1] == 0, "an expression opens the mouth");
    dai_model_release(r, m);
}

}  // namespace

int main() {
    test_life();
    test_expressions();
    dai_render_desc desc{};
    desc.width = desc.height = SIZE;
    desc.msaa = 1;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer unavailable: %s\n", err); return g_fail ? 1 : 77; }
    dai_render_clear_color(r, 0, 0, 0);
    dai_render_sky(r, 0);
    dai_render_ambient(r, { 1, 1, 1 }, { 1, 1, 1 }, 1);
    dai_render_camera(r, { 0, 0, 2 }, { 0, 0, 0 }, { 0, 1, 0 }, 40, 0.1f, 10);
    test_shapes_on_screen(r, false);
    test_shapes_on_screen(r, true);
    test_gaze(r);
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
