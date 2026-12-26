// The form blocks of the modelling core: bodies from cross sections, muscles,
// loops, repeated parts, lines drawn on a surface and patterns that follow a
// bent body. Links only libdaidalos_model.a.

#include "modelling/asset.hpp"
#include "modelling/flow.hpp"
#include "modelling/mask.hpp"
#include "modelling/shapes.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const char *kSkeleton = R"([
  { "name": "hip", "pos": [0, 1, 0], "radius": 0.2 },
  { "name": "neck", "parent": "hip", "pos": [0, 1, 1], "radius": 0.2 },
  { "name": "head", "parent": "neck", "pos": [0, 2, 1], "radius": 0.2 },
  { "name": "arm_l", "parent": "hip", "pos": [0.6, 1, 0], "radius": 0.1 }
])";

bool parse(daijson::Document &doc, const std::string &text) {
    std::string err;
    const bool ok = doc.parse(text.c_str(), text.size(), &err);
    CHECK(ok, "test JSON does not parse: %s", err.c_str());
    return ok;
}

Skeleton skeleton() {
    daijson::Document doc;
    Skeleton sk;
    std::string err;
    if (parse(doc, kSkeleton)) CHECK(read_skeleton(*doc.root(), sk, &err), "%s", err.c_str());
    return sk;
}

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

/* Builds the shape and insists on a closed mesh of the expected size. */
void expect_bounds(const std::string &spec, V3 lo, V3 hi, double tolerance) {
    daijson::Document doc;
    TriMesh m;
    std::string err;
    static const Skeleton sk = skeleton();
    if (!parse(doc, spec)) return;
    CHECK(build_shape(*doc.root(), ShapeContext{ sk }, m, &err), "%s: %s", spec.c_str(), err.c_str());
    if (m.empty()) return;
    const CheckReport r = check_mesh(m);
    CHECK(r.clean(), "%s: %zu open, %zu non manifold, %zu flipped", spec.c_str(), r.open_edges, r.nonmanifold_edges,
          r.flipped_edges);
    V3 from = m.pos[0], to = m.pos[0];
    for (V3 p : m.pos) {
        from = v3(std::fmin(from.x, p.x), std::fmin(from.y, p.y), std::fmin(from.z, p.z));
        to = v3(std::fmax(to.x, p.x), std::fmax(to.y, p.y), std::fmax(to.z, p.z));
    }
    const bool fits = length(sub(from, lo)) < tolerance && length(sub(to, hi)) < tolerance;
    CHECK(fits, "%s: spans %.3f %.3f %.3f to %.3f %.3f %.3f", spec.c_str(), from.x, from.y, from.z, to.x, to.y, to.z);
}

void test_forms() {
    /* a boat: half outlines, narrow at both ends */
    expect_bounds(R"({"type":"sdf","cell":0.04,"nodes":[{"shape":"hull","half":true,"stations":[
        {"at":-1,"outline":[[0,0],[0.2,0.1],[0.2,0.5,1],[0,0.5]]},
        {"at":0,"outline":[[0,0],[0.5,0.1],[0.5,0.5,1],[0,0.5]]},
        {"at":1,"outline":[[0,0],[0.2,0.1],[0.2,0.5,1],[0,0.5]]}]}]})", v3(-0.51, -0.01, -1), v3(0.51, 0.5, 1), 0.06);
    /* along x the outline is z,y */
    expect_bounds(R"({"type":"sdf","cell":0.03,"nodes":[{"shape":"hull","axis":"x","stations":[
        {"at":0,"outline":[[-0.3,0,1],[0.3,0,1],[0.3,0.2,1],[-0.3,0.2,1]]},
        {"at":1,"outline":[[-0.3,0,1],[0.3,0,1],[0.3,0.2,1],[-0.3,0.2,1]]}]}]})", v3(0, 0, -0.3), v3(1, 0.2, 0.3), 0.04);
    expect_bounds(R"({"type":"sdf","cell":0.03,"nodes":[{"shape":"cylinder","a":[0,0,0],"b":[0,1,0],"radius":0.3}]})",
                  v3(-0.3, 0, -0.3), v3(0.3, 1, 0.3), 0.05);
    expect_bounds(R"({"type":"sdf","cell":0.02,"nodes":[{"shape":"muscle","a":[0,0,0],"b":[0,1,0],"radius":0.2}]})",
                  v3(-0.2, 0, -0.2), v3(0.2, 1, 0.2), 0.08);
    /* a node on the left, its twin on the right; a place given from a joint */
    expect_bounds(R"({"type":"sdf","cell":0.03,"nodes":[{"shape":"sphere","at":["arm_l",0.1,0,0],"radius":0.2,"mirror":true}]})",
                  v3(-0.9, 0.8, -0.2), v3(0.9, 1.2, 0.2), 0.05);
    expect_bounds(R"({"type":"loft","closed":true,"rings":32,"radius":0.05,"path":[[1,0,0],[0,0,1],[-1,0,0],[0,0,-1]]})",
                  v3(-1.05, -0.05, -1.05), v3(1.05, 0.05, 1.05), 0.05);
    expect_bounds(R"({"type":"lathe","closed":true,"segments":32,"profile":[[0.5,-0.1],[0.7,-0.1],[0.7,0.1],[0.5,0.1]]})",
                  v3(-0.7, -0.1, -0.7), v3(0.7, 0.1, 0.7), 0.02);
}

Mask mask(const std::string &text) {
    daijson::Document doc;
    Mask m;
    std::string err;
    static const Skeleton sk = skeleton();
    static TextureCache textures("examples/models/park_kit");
    if (parse(doc, text)) CHECK(read_mask(doc.root(), sk, textures, m, &err), "%s: %s", text.c_str(), err.c_str());
    return m;
}

void test_lines_and_regions() {
    const V3 up = v3(0, 1, 0), side = v3(1, 0, 0);
    const Mask gap = mask(R"({"lines":{"axis":"x","width":0.01,"soft":0.01,"paths":[[[0,0,0],[0,1,0]]]}})");
    CHECK(near(mask_weight(gap, v3(0.8, 0.5, 0), side), 1, 1e-9), "a line drawn along x misses the side of the body");
    CHECK(near(mask_weight(gap, v3(0.8, 0.5, 0.1), side), 0, 1e-9), "the line is wider than it says");
    CHECK(near(mask_weight(gap, v3(0.8, 0.5, 0), up), 0, 1e-9), "a line drawn along x smeared over a face that looks up");
    const Mask vein = mask(R"({"lines":{"width":0.01,"soft":0.01,"mirror":true,"paths":[[[0.5,0,0],[0.5,1,0]]]}})");
    CHECK(near(mask_weight(vein, v3(-0.5, 0.5, 0), up), 1, 1e-9), "the mirrored line is missing");
    CHECK(near(mask_weight(vein, v3(0.5, 0.5, 0.3), up), 0, 1e-9), "a line in space reached through the body");
    const Mask box = mask(R"({"within":[[0,0,0],[1,1,1]],"soft":0.1})");
    CHECK(near(mask_weight(box, v3(0.5, 0.5, 0.5), up), 1, 1e-9) && near(mask_weight(box, v3(2, 0.5, 0.5), up), 0, 1e-9),
          "a region does not end where it says");
}

/* Old paint: whole flakes are gone, hardly anything is half gone, and the more is
 * asked for, the more is missing, never the other way round. */
void test_pieces_come_off_whole() {
    const std::string flakes = R"("pieces":{"texture":"textures/flakes.daitex","soft":0.02,"share":)";
    const Mask some = mask("{" + flakes + "0.3}}"), more = mask("{" + flakes + "0.6}}"), none = mask("{" + flakes + "0}}");
    const int kPerSide = 60;
    double gone_some = 0, gone_more = 0;
    int half = 0, grown_back = 0;
    for (int i = 0; i < kPerSide * kPerSide; ++i) {
        const V3 p = v3((i % kPerSide) * 0.013, (i / kPerSide) * 0.013, 0), front = v3(0, 0, 1);
        const double a = mask_weight(some, p, front), b = mask_weight(more, p, front);
        gone_some += a / (kPerSide * kPerSide);
        gone_more += b / (kPerSide * kPerSide);
        half += a > 0.1 && a < 0.9;
        grown_back += b < a;
        CHECK(mask_weight(none, p, front) < 0.01, "a flake is gone where none should be");
    }
    CHECK(gone_some > 0.04 && gone_some < 0.4, "a share of 0.3 takes %.2f of the paint", gone_some);
    CHECK(gone_more > gone_some + 0.15, "twice the share takes %.2f instead of %.2f", gone_more, gone_some);
    CHECK(half < kPerSide * kPerSide * 0.12, "%d places are half gone, flakes have an edge", half);
    CHECK(grown_back == 0, "%d places lose paint with less wear", grown_back);
}

/* The path goes forward and then up: along it, both parts are "forward". */
void test_pattern_follows_a_bend() {
    daijson::Document doc;
    Flow flow;
    std::string err;
    if (!parse(doc, R"([["hip","neck","head"]])")) return;
    CHECK(Flow::read(*doc.root(), skeleton(), flow, &err), "%s", err.c_str());
    Flow::Straight low[Flow::kMost], high[Flow::kMost];
    flow.straighten(v3(0.2, 1, 0.3), v3(1, 0, 0), low);
    flow.straighten(v3(0.2, 1.7, 1), v3(1, 0, 0), high);
    CHECK(near(low[0].p.z, 0.3, 0.1), "0.3 m along the path came out as %.3f", low[0].p.z);
    CHECK(near(high[0].p.z, 1.7, 0.25), "0.7 m past the bend came out as %.3f", high[0].p.z);
    CHECK(near(std::hypot(low[0].p.x, low[0].p.y), 0.2, 0.05), "straightening changed the distance to the axis");
    const V3 n = high[0].normal;
    CHECK(near(std::sqrt(dot(n, n)), 1, 1e-3) && std::fabs(n.z) < 0.1, "a normal across the path did not stay across it");
}

bool pieces(const std::string &parts, std::vector<Piece> &out, std::string *err) {
    static daijson::Document doc;
    static Recipe recipe;
    recipe = Recipe();
    if (!parse(doc, R"({"materials":{"m":{},"other":{}},"parts":)" + parts + "}")) return false;
    out.clear();
    return read_recipe(*doc.root(), "", recipe, err) && build_pieces(recipe, out, err);
}

void test_repeated_parts() {
    std::vector<Piece> made;
    std::string err;
    CHECK(pieces(R"([{"name":"wheel","material":"m","shape":{"type":"box"},"copies":[[0,0,0],{"at":[5,0,0],"scale":[1,1,-1]}]},
                     {"name":"rim","like":"wheel","material":"other"}])", made, &err), "%s", err.c_str());
    if (made.size() != 2) { CHECK(false, "expected two parts, got %zu", made.size()); return; }
    CHECK(made[0].low.triangle_count() == 24, "two copies of a box have %zu triangles", made[0].low.triangle_count());
    CHECK(check_mesh(made[0].low).clean(), "a mirrored copy is inside out");
    CHECK(made[1].low.triangle_count() == 24 && made[1].material->name == "other",
          "a part made like another did not take its shape and copies, or lost its own material");
}

/* A loop hovering over a box comes down onto its lid. */
void test_a_loop_laid_on_a_body() {
    std::vector<Piece> made;
    std::string err;
    CHECK(pieces(R"([{"material":"m","shape":{"type":"box","size":[2,1,2]}},
                     {"material":"m","shape":{"type":"loft","closed":true,"on_surface":true,"direction":[0,1,0],"radius":0.02,
                      "path":[[0.5,3,0],[0,3,0.5],[-0.5,3,0],[0,3,-0.5]]}}])", made, &err), "%s", err.c_str());
    if (made.size() != 2) return;
    double lid = -1e30, top = -1e30;
    for (V3 p : made[0].low.pos) lid = std::fmax(lid, p.y);
    for (V3 p : made[1].low.pos) top = std::fmax(top, p.y);
    CHECK(near(top, lid + 0.02, 0.005), "the loop ends %.3f over a lid at %.3f", top, lid);
}

void test_broken_forms_are_refused() {
    const char *bad[] = {
        R"([{"material":"m","shape":{"type":"sdf","nodes":[{"shape":"hull","stations":[{"at":0,"outline":[[0,0],[1,0],[0,1]]}]}]}}])",
        R"([{"material":"m","shape":{"type":"sdf","nodes":[{"shape":"hull","stations":[
            {"at":0,"outline":[[0,0],[1,0],[0,1]]},{"at":1,"outline":[[0,0],[1,0],[1,1],[0,1]]}]}]}}])",
        R"([{"material":"m","shape":{"type":"sdf","nodes":[{"shape":"hull","stations":[
            {"at":1,"outline":[[0,0],[1,0],[0,1]]},{"at":0,"outline":[[0,0],[1,0],[0,1]]}]}]}}])",
        R"([{"material":"m","shape":{"type":"loft","on_surface":true,"radius":0.1,"path":[[0,0,0],[1,0,0]]}}])",
        R"([{"material":"m","like":"nobody","shape":{"type":"box"}}])",
        R"([{"material":"m","shape":{"type":"box"},"copies":[[1,2]]}])",
    };
    for (const char *parts : bad) {
        std::vector<Piece> made;
        std::string err;
        CHECK(!pieces(parts, made, &err) && !err.empty(), "accepted broken parts: %s", parts);
    }
}

/* What is wrong with one recipe: empty when all its parts are closed. */
std::string faults_of(const std::filesystem::path &path) {
    std::ifstream file(path);
    const std::string recipe_text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    daijson::Document doc;
    Recipe recipe;
    std::vector<Piece> made;
    std::string err;
    if (!doc.parse(recipe_text.c_str(), recipe_text.size(), &err)) return "not JSON: " + err;
    if (!read_recipe(*doc.root(), path.parent_path().string(), recipe, &err) || !build_pieces(recipe, made, &err)) return err.empty() ? "refused" : err;
    std::string faults;
    for (const Piece &p : made) {
        const CheckReport r = check_mesh(p.low);
        if (r.open_edges + r.nonmanifold_edges + r.flipped_edges)
            faults += p.part + ": " + std::to_string(r.open_edges) + " open, " + std::to_string(r.nonmanifold_edges) + " non manifold, " +
                      std::to_string(r.flipped_edges) + " flipped; ";
    }
    return faults;
}

/* Every recipe below examples/models gives closed parts, before any baking. On
 * all cores: one after the other the trees and signs alone take minutes. */
void test_the_example_models_are_clean() {
    std::vector<std::filesystem::path> paths;
    for (const auto &entry : std::filesystem::recursive_directory_iterator("examples/models"))
        if (entry.path().extension() == ".json") paths.push_back(entry.path());
    CHECK(paths.size() >= 50, "found only %zu recipes in examples/models", paths.size());
    std::vector<std::string> faults(paths.size());
    std::atomic<size_t> next{ 0 };
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < std::max(2u, std::min(16u, std::thread::hardware_concurrency())); ++i)
        workers.emplace_back([&] {
            for (size_t k = next++; k < paths.size(); k = next++) faults[k] = faults_of(paths[k]);
        });
    for (std::thread &worker : workers) worker.join();
    for (size_t k = 0; k < paths.size(); ++k) CHECK(faults[k].empty(), "%s: %s", paths[k].string().c_str(), faults[k].c_str());
}

} // namespace

int main() {
    test_forms();
    test_lines_and_regions();
    test_pieces_come_off_whole();
    test_pattern_follows_a_bend();
    test_repeated_parts();
    test_a_loop_laid_on_a_body();
    test_broken_forms_are_refused();
    test_the_example_models_are_clean();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
