// Trees: branches that grow into a crown, what they carry, several pictures in
// one cutout, and parts drawn only in some levels of detail. Links only
// libdaidalos_model.a.

#include "modelling/asset.hpp"
#include "modelling/check.hpp"
#include "modelling/cutout.hpp"
#include "modelling/scatter_element.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

/* Parsed text and what was read and built from it, which points into it. */
struct Reading {
    daijson::Document  doc;
    Recipe             recipe;
    std::vector<Piece> pieces;
    std::string        err;

    bool read(const std::string &text, const std::string &dir = "") {
        return doc.parse(text.c_str(), text.size(), &err) && read_recipe(*doc.root(), dir, recipe, &err);
    }
    bool build(const std::string &text, const std::string &dir = "") {
        return read(text, dir) && build_pieces(recipe, pieces, &err);
    }
};

const char *kTree = R"("growths":{"tree":{"stems":[[[0,0,0],[0,6,0]]],
    "crown":[{"at":[0,5,0],"radii":[2,2,2]}],"places":400,"step":0.25,"clear":0.4,"bare":0.3,"radius":[0.2,0.01],"seed":3}})";
const char *kGreen = R"("materials":{"green":{"gradient":[[0,1,0]]}})";

std::string tree_of(const std::string &shape) {
    return std::string("{") + kGreen + "," + kTree + R"(,"parts":[{"name":"p","material":"green","shape":)" + shape + "}]}";
}

struct Folder {
    std::string path;
    Folder() { char name[] = "/tmp/dai-growth-XXXXXX"; path = mkdtemp(name); }
    ~Folder() { std::filesystem::remove_all(path); }
    void write(const char *name, const std::string &content) const { std::ofstream(path + "/" + name) << content; }
};

void test_branches_grow_into_the_crown() {
    Reading r, again;
    CHECK(r.read(tree_of(R"({"type":"branches","growth":"tree"})")) && again.read(tree_of(R"({"type":"branches","growth":"tree"})")), "%s", r.err.c_str());
    const std::vector<Branch> &branches = r.recipe.growths["tree"].branches, &same = again.recipe.growths["tree"].branches;
    CHECK(branches.size() > 20, "only %zu branches", branches.size());
    CHECK(branches.size() == same.size() && branches.back().points.back().x == same.back().points.back().x, "the same seed grew another tree");
    size_t inside = 0, thicker = 0;
    for (const Branch &b : branches) {
        inside += length(sub(b.points.back(), v3(0, 5, 0))) < 2.3;
        for (size_t i = 1; i < b.radii.size(); ++i) thicker += b.radii[i] > b.radii[i - 1] + 1e-9;
    }
    CHECK(inside == branches.size(), "%zu of %zu tips are outside the crown", branches.size() - inside, branches.size());
    CHECK(thicker == 0, "%zu times a branch grows thicker towards its tip", thicker);
    CHECK(std::fabs(branches[0].radii[0] - 0.2) < 1e-6, "the foot is %.3f thick, expected 0.2", branches[0].radii[0]);
}

void test_wood_is_closed_and_chosen_by_thickness() {
    Reading all, thick;
    CHECK(all.build(tree_of(R"({"type":"branches","growth":"tree"})")), "%s", all.err.c_str());
    CHECK(thick.build(tree_of(R"({"type":"branches","growth":"tree","thickness":[0.15,1]})")), "%s", thick.err.c_str());
    if (all.pieces.empty() || thick.pieces.empty()) return;
    CHECK(check_mesh(all.pieces[0].high).clean(), "the wood is not closed");
    CHECK(thick.pieces[0].high.triangle_count() * 4 < all.pieces[0].high.triangle_count(), "thin branches are among the thick ones");
    for (const char *bad : { R"({"type":"branches","growth":"none"})", R"({"type":"branches","growth":"tree","thickness":[5,9]})" }) {
        Reading refused;
        CHECK(!refused.build(tree_of(bad)) && !refused.err.empty(), "accepted %s", bad);
    }
}

void test_snow_lies_only_on_level_wood() {
    Reading r;
    CHECK(r.build(tree_of(R"({"type":"branches","growth":"tree","load":0.05})")), "%s", r.err.c_str());
    if (r.pieces.empty()) return;
    CHECK(check_mesh(r.pieces[0].high).clean(), "the load is not closed");
    for (V3 p : r.pieces[0].high.pos)
        if (p.y < 1.2) { CHECK(false, "snow on the upright trunk at %.2f %.2f %.2f", p.x, p.y, p.z); break; }
}

void test_leaves_sit_on_thin_wood_and_are_lit_as_a_crown() {
    Reading r, sunk;
    const std::string cards = R"({"type":"scatter","growth":"tree","thickness":[0,0.03],"element":"card","count":300,"length":0.4,"width":0.3,"round":1)";
    CHECK(r.build(tree_of(cards + "}")) && sunk.build(tree_of(cards + R"(,"sink":0.5})")), "%s%s", r.err.c_str(), sunk.err.c_str());
    if (r.pieces.empty() || sunk.pieces.empty()) return;
    const TriMesh &m = r.pieces[0].high;
    CHECK(m.triangle_count() == 300 * 4, "%zu triangles", m.triangle_count());
    size_t outwards = 0;
    double reach = 0, sunk_reach = 0;
    for (size_t i = 0; i < m.pos.size(); ++i) {
        outwards += dot(m.nrm[i], normalise(sub(m.pos[i], v3(0, 5, 0)))) > 0.95;
        reach += length(sub(m.pos[i], v3(0, 5, 0)));
        sunk_reach += length(sub(sunk.pieces[0].high.pos[i], v3(0, 5, 0)));
    }
    CHECK(outwards == m.pos.size(), "%zu of %zu normals do not point out of the crown", m.pos.size() - outwards, m.pos.size());
    CHECK(sunk_reach < reach, "sunk cards do not lie further inside");
}

/* All the same way they would be a line seen from beside. */
void test_upright_cards_face_all_ways() {
    Reading r;
    CHECK(r.build(tree_of(R"({"type":"scatter","element":"card","path":[[0,0,0],[0.1,0,0]],"direction":[0,1,0],"count":40,"width":1,"length":1,"fold":0,"jitter":0})")), "%s", r.err.c_str());
    if (r.pieces.empty()) return;
    double x = 0, z = 0;
    for (V3 n : r.pieces[0].high.nrm) { x += std::fabs(n.x); z += std::fabs(n.z); }
    CHECK(x > 0.5 * z && z > 0.5 * x, "the cards face x %.0f, z %.0f", x, z);
}

const char *kLevels = R"({"lods":[[0.5,0.6],[0.2,0.1]],"materials":{"a":{"gradient":[[1,1,1]]},"b":{"gradient":[[0,0,0]]},"baked":{"color":[1,0,0]}},"parts":[
    {"name":"near","material":"a","levels":[0,0],"shape":{"type":"scatter","path":[[0,0,0],[0,1,0]],"count":100}},
    {"name":"far","material":"a","levels":[1,2],"shape":{"type":"scatter","path":[[0,0,0],[0,1,0]],"count":10}},
    {"name":"only_near","material":"b","levels":[0,0],"shape":{"type":"box"}})";

void test_parts_are_drawn_in_their_levels() {
    Reading r;
    Model model;
    CHECK(r.build(std::string(kLevels) + "]}") && assemble(r.recipe, r.pieces, model, &r.err), "%s", r.err.c_str());
    if (model.surfaces.size() != 2 || model.lods.size() != 2) { CHECK(false, "%zu surfaces, %zu levels", model.surfaces.size(), model.lods.size()); return; }
    const size_t needle = model.surfaces[0].mesh.triangle_count() / 100;
    CHECK(model.surfaces[0].mesh.triangle_count() == 100 * needle, "the far part is in the full model");
    for (const Level &level : model.lods) {
        CHECK(level.surfaces[0].mesh.triangle_count() == 10 * needle, "%zu triangles, not those of the far part", level.surfaces[0].mesh.triangle_count());
        /* the renderer puts a cube in the place of an empty one */
        CHECK(level.surfaces[1].mesh.triangle_count() == 1, "a surface without triangles, or a part that is not in this level");
    }
    CHECK(model.lods[0].step.screen == 0.6 && model.lods[1].step.screen == 0.1, "the levels take over at another size");
    for (const char *bad : { R"(,{"material":"a","levels":[0,3],"shape":{"type":"box"}}]})", R"(,{"material":"baked","levels":[0,0],"shape":{"type":"box"}}]})" }) {
        Reading refused;
        CHECK(!refused.build(std::string(kLevels) + bad) && !refused.err.empty(), "accepted %s", bad);
    }
}

std::string pictures(const std::string &second) {
    return R"({"materials":{"red":{"gradient":[[1,0,0]]},"cut":{"cutout":{"size":64,"pictures":[
        {"parts":[{"material":"red","shape":{"type":"box","size":[1,0.1,1]},"at":[0,0,0.5]}]},{"parts":[)" + second + R"(]}]}}},
        "parts":[{"material":"cut","shape":{"type":"scatter","element":"card","picture":1,"path":[[0,0,0],[0,1,0]],"count":3}}]})";
}

void test_a_picture_may_show_an_earlier_one() {
    const std::string card = R"({"material":"cut","shape":{"type":"scatter","element":"card","path":[[0,0,0],[0,0,1]],"span":[0,0],"count":1,"length":1,"width":1,"angle":0,"fold":0,"jitter":0,"picture":)";
    Reading r, itself;
    Maps maps;
    CHECK(r.build(pictures(card + "0}}")) && photograph(r.recipe, r.recipe.materials.at("cut"), maps, &r.err), "%s", r.err.c_str());
    if (maps.size != 64 || r.pieces.empty()) return;
    const auto alpha = [&](int x, int y) { return maps.base[(size_t(y) * 64 + x) * 4 + 3]; };
    /* two by two cells of 32: the second is a kite of the full first one */
    CHECK(alpha(16, 16) == 255 && alpha(48, 10) == 255 && alpha(34, 28) == 0 && alpha(16, 48) == 0, "the pictures are not in their cells");
    for (Uv uv : r.pieces[0].high.uv) CHECK(uv[0] >= 0.5 && uv[1] <= 0.5, "a card shows %.2f %.2f, outside its picture", uv[0], uv[1]);
    CHECK(itself.read(pictures(card + "1}}")) && !photograph(itself.recipe, itself.recipe.materials.at("cut"), maps, &itself.err), "a picture of itself was accepted");
    Reading none;
    CHECK(!none.build(pictures(card + "2}}")) || !photograph(none.recipe, none.recipe.materials.at("cut"), maps, &none.err), "accepted a picture that is not there");
}

/* Largest gap between neighbours around the trunk, in degrees, among eight in a row. */
double widest_gap(const TriMesh &m, size_t per_copy) {
    std::vector<double> turns;
    for (size_t i = 0; i < m.pos.size(); i += per_copy) {
        V3 middle = v3(0, 0, 0);
        for (size_t k = 0; k < per_copy; ++k) middle = add(middle, m.pos[i + k]);
        turns.push_back(std::atan2(middle.x, middle.z) * 57.29577951308232);
    }
    double widest = 0;
    for (size_t i = 0; i + 8 <= turns.size(); ++i) {
        std::vector<double> eight(turns.begin() + i, turns.begin() + i + 8);
        std::sort(eight.begin(), eight.end());
        for (size_t k = 0; k < 8; ++k) widest = std::max(widest, k ? eight[k] - eight[k - 1] : eight[0] + 360 - eight[7]);
    }
    return widest;
}

void test_a_thinner_spiral_has_no_bare_side() {
    const std::string part = R"({"parts":[{"material":"g","at":[0,0,1],"shape":{"type":"box"},"spiral":{"count":100,"height":[0,10]})";
    const std::string rest = R"(}],"materials":{"g":{"gradient":[[1,1,1]]}}})";
    Reading full;
    CHECK(full.build(part + rest), "%s", full.err.c_str());
    if (full.pieces.empty()) return;
    const size_t per_copy = full.pieces[0].high.pos.size() / 100;
    for (const char *keep : { "0.2", "0.25", "0.4", "0.62" }) {
        Reading r;
        CHECK(r.build(part + ",\"keep\":" + keep + rest), "%s", r.err.c_str());
        if (r.pieces.empty()) continue;
        const TriMesh &m = r.pieces[0].high;
        CHECK(std::fabs(double(m.pos.size() / per_copy) - 100 * std::atof(keep)) <= 1, "%zu copies of 100 for %s", m.pos.size() / per_copy, keep);
        CHECK(widest_gap(m, per_copy) < 90, "with %s of them %.0f degrees are bare", keep, widest_gap(m, per_copy));
    }
}

void test_a_growth_like_that_of_another_recipe() {
    Folder folder;
    const std::string part = R"("parts":[{"material":"green","shape":{"type":"branches","growth":"tree"}}])";
    folder.write("summer.json", std::string("{") + kGreen + "," + kTree + "," + part + "}");
    folder.write("wide.json", R"({"like":"summer.json","growths":{"tree":{"crown":[{"at":[3,5,0],"radii":[2,2,2]}],"places":300}}})");
    folder.write("loop.json", std::string("{") + kGreen + R"(,"growths":{"tree":{"like":"loop.json"}},)" + part + "}");
    Reading wide, winter;
    CHECK(wide.read(R"({"like":"wide.json"})", folder.path), "%s", wide.err.c_str());
    CHECK(winter.read(R"({"like":"summer.json","growths":{"tree":{"like":"wide.json"}}})", folder.path), "%s", winter.err.c_str());
    CHECK(winter.recipe.growths["tree"].branches.size() == wide.recipe.growths["tree"].branches.size() &&
          winter.recipe.growths["tree"].crown[0].at.x == 3, "the winter tree has another wood");
    for (const char *bad : { R"({"like":"loop.json"})", R"({"like":"summer.json","growths":{"bush":{"like":"wide.json"}}})" }) {
        Reading refused;
        CHECK(!refused.read(bad, folder.path) && !refused.err.empty(), "accepted %s", bad);
    }
}

/* What a level costs before the atlas is baked. */
size_t triangles_in(const Reading &r, size_t level) {
    double sum = 0;
    for (const Piece &p : r.pieces) {
        if (p.authored() && !p.in_level(static_cast<int>(level))) continue;
        sum += p.low.triangle_count() * (p.authored() || !level ? 1 : r.recipe.lods[level - 1].ratio);
    }
    return static_cast<size_t>(sum);
}

void test_every_plant_is_light_far_away() {
    size_t seen = 0;
    for (const auto &entry : std::filesystem::directory_iterator("examples/models/trees")) {
        if (entry.path().extension() != ".json") continue;
        std::ifstream file(entry.path());
        Reading r;
        const std::string recipe((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()), name = entry.path().filename().string();
        CHECK(r.build(recipe, entry.path().parent_path().string()), "%s: %s", name.c_str(), r.err.c_str());
        CHECK(r.recipe.lods.size() >= 2 && triangles_in(r, r.recipe.lods.size()) < 1000, "%s: %zu triangles in its coarsest level", name.c_str(),
              triangles_in(r, r.recipe.lods.size()));
        ++seen;
    }
    CHECK(seen >= 30, "found only %zu plants", seen);
}

} // namespace

int main() {
    test_branches_grow_into_the_crown();
    test_wood_is_closed_and_chosen_by_thickness();
    test_snow_lies_only_on_level_wood();
    test_leaves_sit_on_thin_wood_and_are_lit_as_a_crown();
    test_upright_cards_face_all_ways();
    test_parts_are_drawn_in_their_levels();
    test_a_picture_may_show_an_earlier_one();
    test_a_thinner_spiral_has_no_bare_side();
    test_a_growth_like_that_of_another_recipe();
    test_every_plant_is_light_far_away();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
