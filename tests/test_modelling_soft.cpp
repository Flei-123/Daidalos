// The soft side of the modelling core: stuffed cushions, hanging and fallen
// cloth, leaves with a blade, and the glass that shows what lies behind it.
// Links only libdaidalos_model.a.

#include "modelling/asset.hpp"
#include "modelling/shapes.hpp"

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

struct Bounds { V3 lo, hi; };

Bounds bounds_of(const TriMesh &m) {
    Bounds b{ v3(1e30, 1e30, 1e30), v3(-1e30, -1e30, -1e30) };
    for (V3 p : m.pos) {
        b.lo = v3(std::fmin(b.lo.x, p.x), std::fmin(b.lo.y, p.y), std::fmin(b.lo.z, p.z));
        b.hi = v3(std::fmax(b.hi.x, p.x), std::fmax(b.hi.y, p.y), std::fmax(b.hi.z, p.z));
    }
    return b;
}

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

bool read(const std::string &text, Recipe &recipe, std::string *err) {
    static daijson::Document doc;
    recipe = Recipe();
    return doc.parse(text.c_str(), text.size(), err) && read_recipe(*doc.root(), "", recipe, err);
}

bool pieces(const std::string &parts, std::vector<Piece> &out, std::string *err) {
    static Recipe recipe;
    out.clear();
    return read(R"({"materials":{"m":{}},"parts":)" + parts + "}", recipe, err) && build_pieces(recipe, out, err);
}

/* The mesh of the last part. Insists on closed parts. */
TriMesh built(const std::string &parts) {
    std::vector<Piece> made;
    std::string err;
    CHECK(pieces(parts, made, &err) && !made.empty(), "%s: %s", parts.c_str(), err.c_str());
    if (made.empty()) return {};
    CHECK(check_mesh(made.back().low).clean(), "not a closed mesh: %s", parts.c_str());
    return made.back().low;
}

bool same(const TriMesh &a, const TriMesh &b) {
    if (a.pos.size() != b.pos.size() || a.idx != b.idx) return false;
    for (size_t i = 0; i < a.pos.size(); ++i)
        if (a.pos[i].x != b.pos[i].x || a.pos[i].y != b.pos[i].y || a.pos[i].z != b.pos[i].z) return false;
    return true;
}

const char *kCushion = R"([{"material":"m","shape":{"type":"cushion","size":[0.5,0.14,0.5],"cell":0.035,"steps":120}}])";

void test_a_cushion_is_stuffed() {
    const TriMesh one = built(kCushion);
    const Bounds b = bounds_of(one);
    CHECK(b.hi.y - b.lo.y > 0.09 && b.hi.y - b.lo.y < 0.24, "a cushion 0.14 m thick came out as %.3f", b.hi.y - b.lo.y);
    CHECK(b.hi.x - b.lo.x < 0.56, "it grew to %.3f m", b.hi.x - b.lo.x);
    CHECK(same(one, built(kCushion)), "the same recipe gave another cushion");
}

void test_a_curtain_hangs() {
    const Bounds b = bounds_of(built(R"([{"material":"m","shape":{"type":"drape","size":[1.0,1.5],"cell":0.1,
        "cell_across":0.02,"thickness":0.004,"folds":{"count":5,"depth":0.08},"steps":80}}])"));
    CHECK(near(b.hi.y, 0, 0.02), "its rail is at %.3f", b.hi.y);
    CHECK(near(b.lo.y, -1.5, 0.08), "its hem is at %.3f", b.lo.y);
    CHECK(b.hi.z - b.lo.z > 0.04, "it has no folds, %.3f m deep", b.hi.z - b.lo.z);
}

/* A cloth let go over a box lies on its lid and hangs down beside it. */
void test_a_cloth_falls_over_a_body() {
    const Bounds b = bounds_of(built(R"([{"material":"m","shape":{"type":"box","size":[0.5,0.5,0.5]}},
        {"material":"m","shape":{"type":"drape","size":[0.9,0.4],"cell":0.05,"on_surface":true,"from":[0,0.3,0],
         "thickness":0.006,"steps":240}}])"));
    CHECK(b.hi.y > 0.25 && b.hi.y < 0.29, "on a lid at 0.25 it lies at %.3f", b.hi.y);
    CHECK(b.lo.y < 0.18, "it does not hang down, lowest point %.3f", b.lo.y);
}

void test_leaves_have_a_blade() {
    const char *leaves = R"([{"material":"m","shape":{"type":"scatter","element":"%s","count":40,"length":0.2,"width":0.08,
        "paths":[[[0,0,0],[0,1,0]]]%s}}])";
    char text[512];
    std::snprintf(text, sizeof text, leaves, "leaf", "");
    const size_t plain = built(text).triangle_count();
    std::snprintf(text, sizeof text, leaves, "blade", ",\"rows\":4,\"bend\":50,\"fold\":15");
    CHECK(built(text).triangle_count() > plain, "a blade is no finer than a flat leaf");
}

void test_fallen_leaves_lie_flat() {
    std::vector<Piece> made;
    std::string err;
    CHECK(pieces(R"([{"material":"m","shape":{"type":"scatter","element":"blade","path":[[0,0,0],[2,0,0]],"count":60,
        "length":0.08,"width":0.05,"bend":0,"fold":0,"lying":true,"stray":0.3}}])", made, &err), "%s", err.c_str());
    if (made.size() != 1) return;
    const Bounds b = bounds_of(made[0].high);
    CHECK(b.hi.y - b.lo.y < 0.01, "a fallen leaf stands %.3f m high", b.hi.y - b.lo.y);
    CHECK(b.hi.z - b.lo.z > 0.4, "leaves keep to a line, %.2f m wide", b.hi.z - b.lo.z);
}

void test_broken_cloth_is_refused() {
    const char *bad[] = {
        R"([{"material":"m","shape":{"type":"cushion","size":[0.5,0,0.5]}}])",
        R"([{"material":"m","shape":{"type":"cushion","size":[0.5,0.1,0.5],"cell":0}}])",
        R"([{"material":"m","shape":{"type":"drape","size":[1,1],"cell":0.1}}])",
        R"([{"material":"m","shape":{"type":"drape","size":[1,1],"cell":0.1,"on_surface":true,"from":[0,1,0]}}])",
    };
    for (const char *parts : bad) {
        std::vector<Piece> made;
        std::string err;
        CHECK(!pieces(parts, made, &err) && !err.empty(), "accepted broken cloth: %s", parts);
    }
}

/* Darkest baked occlusion of a floor with a block standing in it. */
int darkest_floor(const char *block_says) {
    static Recipe recipe;
    std::vector<Piece> made;
    Model model;
    std::string err;
    const bool ok = read(std::string(R"({"materials":{"floor":{"color":[0.5,0.5,0.5]},
        "block":{"gradient":[[1,1,1],[1,1,1]],"along":"y"}},"parts":[
        {"material":"floor","shape":{"type":"box","size":[2,0.1,2]}},
        {"material":"block",)") + block_says + R"("shape":{"type":"box","size":[0.5,1,0.5]}}],
        "bake":{"size":64,"ao_rays":16}})", recipe, &err)
        && build_pieces(recipe, made, &err) && assemble(recipe, made, model, &err);
    CHECK(ok && !model.surfaces.empty(), "%s", err.c_str());
    int darkest = 255;
    for (size_t i = 0; ok && i < model.surfaces[0].maps.orm.size(); i += 4)
        darkest = std::min(darkest, int(model.surfaces[0].maps.orm[i]));
    return darkest;
}

void test_a_part_that_swings_away_leaves_no_shadow() {
    const int usual = darkest_floor(""), without = darkest_floor(R"("shades":false,)");
    CHECK(usual < 100, "a block darkens the floor under it to %d only", usual);
    CHECK(without > usual + 100, "a part that shades nothing still darkens the floor to %d", without);
}

bool model_of(const std::string &materials, Model &out, std::string *err) {
    static Recipe recipe;
    std::vector<Piece> made;
    return read(R"({"materials":{"wall":{"color":[0.5,0.5,0.5]},)" + materials + R"(},
        "parts":[{"material":"wall","shape":{"type":"box"}},
                 {"material":"pane","at":[0.8,0,0],"mirror":true,
                  "shape":{"type":"box","size":[0.075,0.05,0.03],"modifiers":[{"type":"bevel","width":0.01,"segments":2}]}}],
        "bake":{"size":64,"ao_rays":16},"lods":[0.45,0.16]})", recipe, err)
        && build_pieces(recipe, made, err) && assemble(recipe, made, out, err);
}

const char *kGlass = R"("pane":{"gradient":[[1,1,1],[1,1,1]],"along":"y","transparency":0.8})";

void test_glass_is_seen_through() {
    Model model;
    std::string err;
    CHECK(model_of(kGlass, model, &err), "%s", err.c_str());
    if (model.surfaces.size() != 2) { CHECK(false, "expected wall and glass, got %zu surfaces", model.surfaces.size()); return; }
    CHECK(model.surfaces[0].transparency == 0, "the wall became see-through");
    CHECK(near(model.surfaces[1].transparency, 0.8, 1e-6), "the pane lost its transparency");
    CHECK(!model_of(R"("pane":{"color":[1,1,1],"transparency":0.8})", model, &err) && !err.empty(),
          "a baked material took a transparency it cannot carry");
}

void test_thick_glass_bends() {
    Model model;
    std::string err;
    CHECK(model_of(R"("pane":{"gradient":[[1,1,1],[1,1,1]],"transparency":0.9,"thickness":0.02,"refraction":1.6})", model, &err),
          "%s", err.c_str());
    CHECK(model.surfaces.size() == 2 && near(model.surfaces[1].thickness, 0.02, 1e-6) &&
          near(model.surfaces[1].refraction, 1.6, 1e-6), "the pane lost its thickness or its refraction");
    CHECK(!model_of(R"("pane":{"gradient":[[1,1,1],[1,1,1]],"thickness":0.02})", model, &err) && !err.empty(),
          "a solid material took a thickness of glass");
}

void test_leaves_let_light_through() {
    Model model;
    std::string err;
    CHECK(model_of(R"("pane":{"gradient":[[0,1,0],[0,1,0]],"translucency":0.4})", model, &err), "%s", err.c_str());
    CHECK(model.surfaces.size() == 2 && near(model.surfaces[1].translucency, 0.4, 1e-6), "the leaf lost its translucency");
    CHECK(!model_of(R"("pane":{"color":[1,1,1],"translucency":0.4})", model, &err) && !err.empty(),
          "a baked material took a translucency it cannot carry");
}

/* A surface with no triangles left is drawn as a stand-in cube. */
void test_no_level_loses_a_surface() {
    Model model;
    std::string err;
    CHECK(model_of(kGlass, model, &err), "%s", err.c_str());
    for (const Level &level : model.lods)
        for (const Surface &s : level.surfaces)
            CHECK(s.mesh.triangle_count() > 0, "%s has no triangles at ratio %.2f", s.name.c_str(), level.step.ratio);
}

} // namespace

int main() {
    test_a_cushion_is_stuffed();
    test_a_curtain_hangs();
    test_a_cloth_falls_over_a_body();
    test_leaves_have_a_blade();
    test_fallen_leaves_lie_flat();
    test_broken_cloth_is_refused();
    test_glass_is_seen_through();
    test_thick_glass_bends();
    test_a_part_that_swings_away_leaves_no_shadow();
    test_leaves_let_light_through();
    test_no_level_loses_a_surface();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
