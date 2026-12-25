// Cards, the pictures they carry, flat plates and recipes that say only what is
// different from another recipe. Links only libdaidalos_model.a.

#include "modelling/asset.hpp"
#include "modelling/cutout.hpp"
#include "modelling/shapes.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

/* Parsed text and what was read from it, which points into it. */
struct Reading {
    daijson::Document doc;
    Recipe            recipe;
    std::string       err;

    bool read(const std::string &text, const std::string &dir = "") {
        return doc.parse(text.c_str(), text.size(), &err) && read_recipe(*doc.root(), dir, recipe, &err);
    }
};

bool shape(const std::string &spec, TriMesh &out, std::string *err) {
    daijson::Document doc;
    const Skeleton none;
    return doc.parse(spec.c_str(), spec.size(), err) && build_shape(*doc.root(), ShapeContext{ none }, out, err);
}

double volume(const TriMesh &m) {
    double sum = 0;
    for (size_t i = 0; i < m.idx.size(); i += 3)
        sum += dot(m.pos[m.idx[i]], cross(m.pos[m.idx[i + 1]], m.pos[m.idx[i + 2]])) / 6;
    return sum;
}

void test_a_card_is_a_closed_kite_with_its_front_up() {
    TriMesh m;
    std::string err;
    CHECK(shape(R"({"type":"scatter","element":"card","path":[[0,0,0],[0,0,1]],"count":1,"span":[0,0],
                    "length":2,"width":1,"angle":0,"jitter":0})", m, &err), "%s", err.c_str());
    CHECK(m.triangle_count() == 4 && check_mesh(m).clean(), "%zu triangles, or not closed", m.triangle_count());
    CHECK(volume(m) > 0, "the card is inside out");
    for (size_t v = 0; v < m.pos.size(); ++v) {
        CHECK(std::fabs(m.uv[v][1] - m.pos[v].z / 2) < 1e-5, "the picture does not run from the base to the tip");
        /* a mirrored picture would turn its normals round */
        if (m.pos[v].x > 0.1) CHECK(m.uv[v][0] > 0.9, "x of the picture is on the wrong side");
    }
}

const char *kTwig = R"({"materials":{
    "green":{"gradient":[[0.2,0.8,0.2],[0.2,0.8,0.2]]},
    "twig":{"cutout":{"size":64,"parts":[{"material":"green","shape":{"type":"box","size":[0.5,0.1,0.5]},"at":[0.25,0,0.25]}]}}},
    "parts":[{"material":"twig","shape":{"type":"scatter","element":"card","path":[[0,0,0],[0,1,0]],"count":3}}]})";

/* The box covers x 0..0.5 and z 0..0.5: the quarter with u > 0.5, v < 0.5. */
void test_the_picture_shows_the_parts_and_holes_around_them() {
    Reading r;
    CHECK(r.read(kTwig), "%s", r.err.c_str());
    Maps maps;
    if (!r.recipe.materials.count("twig")) return;
    CHECK(photograph(r.recipe, r.recipe.materials.at("twig"), maps, &r.err), "%s", r.err.c_str());
    if (maps.size != 64) { CHECK(false, "the picture is %d wide", maps.size); return; }
    auto texel = [&](int x, int y) { return &maps.base[(size_t(y) * 64 + x) * 4]; };
    CHECK(texel(48, 16)[3] == 255 && texel(48, 16)[1] > 150, "the box is missing");
    CHECK(texel(16, 16)[3] == 0 && texel(48, 48)[3] == 0, "no hole beside the box");
    CHECK(texel(16, 16)[1] > 150, "the hole is black, its rim will be too");
    CHECK(maps.normal[(16 * 64 + 48) * 4 + 2] > 250, "a level top does not look up");
}

/* gputex keeps the leaves of a cutout in the distance; it takes a picture for
 * one when nine tenths of it are either there or not. */
void test_a_needle_has_a_sharp_edge() {
    Reading r;
    Maps maps;
    CHECK(r.read(R"({"materials":{"green":{"gradient":[[0,1,0],[0,1,0]]},"twig":{"cutout":{"size":128,"parts":[{"material":"green",
        "shape":{"type":"scatter","flat":true,"path":[[0,0,0],[0,0,1]],"count":60,"length":0.3,"width":0.02}}]}}},"parts":[{}]})"), "%s", r.err.c_str());
    if (!r.recipe.materials.count("twig")) return;
    CHECK(photograph(r.recipe, r.recipe.materials.at("twig"), maps, &r.err), "%s", r.err.c_str());
    size_t clear = 0;
    for (size_t i = 3; i < maps.base.size(); i += 4) clear += maps.base[i] < 32 || maps.base[i] >= 224;
    CHECK(clear * 40 >= maps.base.size() * 9, "only %zu of %zu texels are there or not", clear, maps.base.size() / 4);
}

void test_a_cutout_reaches_the_surface() {
    Reading r;
    std::vector<Piece> pieces;
    Model model;
    CHECK(r.read(kTwig) && build_pieces(r.recipe, pieces, &r.err) && assemble(r.recipe, pieces, model, &r.err), "%s", r.err.c_str());
    CHECK(model.surfaces.size() == 1 && model.surfaces[0].cutoff > 0, "the surface has no holes");
}

void test_a_plate_with_a_hollow_and_a_round_rim() {
    TriMesh sharp, round;
    std::string err;
    const std::string corner = R"({"type":"plate","depth":0.2,"outline":[[0,0],[2,0],[2,1],[1,1],[1,2],[0,2]])";
    CHECK(shape(corner + "}", sharp, &err), "%s", err.c_str());
    CHECK(check_mesh(sharp).clean() && std::fabs(volume(sharp) - 0.6) < 1e-6, "volume %.4f, expected 0.6", volume(sharp));
    CHECK(shape(corner + R"(,"rim":0.05,"inset":0.1})", round, &err), "%s", err.c_str());
    V3 lo, hi;
    bounds(round, &lo, &hi);
    CHECK(check_mesh(round).clean() && volume(round) > 0 && volume(round) < 0.5, "the rim is broken");
    CHECK(std::fabs(lo.x - 0.1) < 1e-6 && std::fabs(hi.x - 1.9) < 1e-6 && std::fabs(hi.z - 0.1) < 1e-6, "inset or depth is wrong");
}

/* A ball of radius 1 in fur, with whatever else stands before it. */
bool furry_ball(const std::string &between, const std::string &fur, std::vector<Piece> &pieces, std::string *err) {
    static Reading r;
    pieces.clear();
    const bool ok = r.read(R"({"materials":{"m":{"gradient":[[1,1,1]]}},"parts":[
        {"name":"ball","material":"m","shape":{"type":"sdf","cell":0.1,"nodes":[{"shape":"sphere","at":[0,0,0],"radius":1}]}},)" +
        between + R"({"name":"coat","material":"m","shape":{"type":"fur","count":800,"length":0.2,"width":0.1,"jitter":0.1,)" + fur + "}}]}") &&
        build_pieces(r.recipe, pieces, &r.err);
    *err = r.err;
    return ok && !pieces.empty();
}

/* Four corners per tuft: base, tip, two sides. */
void test_fur_lies_the_way_it_is_combed() {
    std::vector<Piece> pieces;
    std::string err;
    CHECK(furry_ball("", R"("on":["ball"],"comb":[0,-1,0],"lift":20)", pieces, &err), "%s", err.c_str());
    if (pieces.size() != 2) return;
    const TriMesh &m = pieces[1].low;
    CHECK(check_mesh(m).clean() && volume(m) > 0, "the tufts are open or inside out");
    CHECK(m.pos.size() > 4 * 700, "only %zu tufts", m.pos.size() / 4);
    size_t outside = 0, down = 0, lit = 0, above = 0;
    for (size_t i = 0; i < m.pos.size(); i += 4) {
        outside += length(m.pos[i]) < 1 && length(m.pos[i + 1]) > 1;
        down += m.pos[i + 1].y < m.pos[i].y || std::fabs(m.pos[i].y) > 0.9;
        lit += dot(m.nrm[i], normalise(m.pos[i])) > 0.95;
        above += m.pos[i].y > 0;
    }
    const size_t tufts = m.pos.size() / 4;
    CHECK(outside == tufts, "%zu of %zu tufts do not grow out of the skin", tufts - outside, tufts);
    CHECK(down == tufts, "%zu of %zu tufts stand against the comb", tufts - down, tufts);
    CHECK(lit == tufts, "%zu of %zu tufts are not lit like the skin", tufts - lit, tufts);
    CHECK(above * 10 > tufts * 4 && above * 10 < tufts * 6, "%zu of %zu tufts are on the upper half", above, tufts);
}

void test_fur_keeps_clear_of_other_parts() {
    std::vector<Piece> pieces;
    std::string err;
    const char *cap = R"({"name":"cap","material":"m","at":[0,1.5,0],"shape":{"type":"box","size":[3,2,3]}},)";
    CHECK(furry_ball(cap, R"("on":["ball"])", pieces, &err), "%s", err.c_str());
    if (pieces.size() != 3) return;
    for (V3 p : pieces[2].low.pos)
        if (p.y > 0.55) { CHECK(false, "a tuft reaches into the cap at y %.2f", p.y); break; }
    CHECK(!furry_ball("", R"("on":["head"])", pieces, &err), "accepted fur on a part that is not there");
    CHECK(furry_ball("", R"("on":["ball"],"mask":{"height":[0.2,0.21]})", pieces, &err), "%s", err.c_str());
    if (pieces.size() == 2)
        for (V3 p : pieces[1].low.pos) if (p.y < -0.1) { CHECK(false, "the mask is not kept"); break; }
}

struct Folder {
    std::string path;
    Folder() { char name[] = "/tmp/dai-like-XXXXXX"; path = mkdtemp(name); }
    ~Folder() { std::filesystem::remove_all(path); }
    void write(const char *name, const std::string &content) const { std::ofstream(path + "/" + name) << content; }
};

void test_a_recipe_like_another() {
    Folder folder;
    folder.write("base.json", R"({"name":"base","lods":[0.5],"materials":{"a":{"color":[1,0,0]},"b":{"color":[0,1,0]}},
        "parts":[{"name":"one","material":"a","at":[1,0,0],"shape":{"type":"box"}},{"name":"two","like":"one","material":"b"}]})");
    folder.write("loop.json", R"({"like":"loop.json"})");
    Reading r;
    CHECK(r.read(R"({"like":"base.json","name":"own","materials":{"a":{"color":[0,0,1]}},
        "parts":[{"name":"one","at":[5,0,0]},{"name":"three","like":"two"}]})", folder.path), "%s", r.err.c_str());
    std::vector<Piece> pieces;
    CHECK(build_pieces(r.recipe, pieces, &r.err), "%s", r.err.c_str());
    CHECK(r.recipe.name == "own" && r.recipe.lod_ratios.size() == 1, "name or lods are wrong");
    CHECK(r.recipe.materials.at("a").color.z == 1 && r.recipe.materials.at("b").color.y == 1, "the materials are not merged");
    CHECK(pieces.size() == 3, "%zu parts, expected 3", pieces.size());
    /* "two" is like "one", which this recipe has moved */
    for (const Piece &p : pieces) CHECK(p.low.pos[0].x > 4, "%s stayed at its old place", p.part.c_str());
    for (const char *bad : { R"({"like":"loop.json"})", R"({"like":"none.json"})", R"({"like":"../base.json"})",
                             R"({"like":"base.json","without":["three"]})" }) {
        Reading broken;
        CHECK(!broken.read(bad, folder.path) && !broken.err.empty(), "accepted %s", bad);
    }
}

void test_a_variant_moves_joints_and_drops_parts() {
    Folder folder;
    folder.write("base.json", R"({"materials":{"m":{"color":[1,0,0]}},
        "skeleton":[{"name":"hip","pos":[0,1,0],"radius":0.3},{"name":"knee_l","parent":"hip","pos":[0.1,0.5,0],"radius":0.2}],
        "parts":[{"name":"leg","material":"m","shape":{"type":"box"}},{"name":"boot","material":"m","shape":{"type":"box"}}]})");
    Reading r;
    CHECK(r.read(R"({"like":"base.json","skeleton":[{"name":"knee_l","pos":[0.1,0.2,0]}],"without":["boot"]})", folder.path), "%s", r.err.c_str());
    const Skeleton &sk = r.recipe.skeleton;
    CHECK(sk.joints.size() == 3 && sk.joints[sk.find("knee_r")].pos.y == 0.2, "the knees were not moved");
    CHECK(sk.joints[sk.find("knee_l")].radius == 0.2 && sk.joints[sk.find("knee_l")].parent == 0, "the knee lost what it did not say itself");
    CHECK(r.recipe.parts && r.recipe.parts->size() == 1, "the boot is still there");
}

void test_broken_recipes_are_refused() {
    const char *bad[] = {
        R"({"materials":{"m":{"cutout":{}}},"parts":[{}]})",
        R"({"materials":{"m":{"cutout":{"parts":[{"shape":{"type":"box"}}]},"gradient":[[1,1,1]]}},"parts":[{}]})",
    };
    for (const char *text : bad) { Reading r; CHECK(!r.read(text) && !r.err.empty(), "accepted %s", text); }
    TriMesh m;
    std::string err;
    CHECK(!shape(R"({"type":"plate","outline":[[0,0],[1,0]]})", m, &err), "accepted an outline of two points");
    CHECK(!shape(R"({"type":"plate","depth":0.1,"rim":0.2,"outline":[[0,0],[1,0],[0,1]]})", m, &err), "accepted a rim deeper than the plate");
}

} // namespace

int main() {
    test_a_card_is_a_closed_kite_with_its_front_up();
    test_the_picture_shows_the_parts_and_holes_around_them();
    test_a_needle_has_a_sharp_edge();
    test_a_cutout_reaches_the_surface();
    test_a_plate_with_a_hollow_and_a_round_rim();
    test_fur_lies_the_way_it_is_combed();
    test_fur_keeps_clear_of_other_parts();
    test_a_recipe_like_another();
    test_a_variant_moves_joints_and_drops_parts();
    test_broken_recipes_are_refused();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
