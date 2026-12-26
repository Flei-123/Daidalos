// Words as solid letters (shape "text"). Links only libdaidalos_model.a; run in the
// project root, it reads the fonts of examples/models/fonts.

#include "modelling/asset.hpp"
#include "modelling/check.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

using namespace daimodel;

static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
        if (cond) { ++g_pass; } \
        else { ++g_fail; std::printf("  FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
    } while (0)

namespace {

const char *kFonts[] = { "Chango-Regular.ttf", "OleoScript-Bold.ttf", "Righteous-Regular.ttf" };

struct Built {
    daijson::Document  doc;
    Recipe             recipe;
    std::vector<Piece> pieces;
    std::string        err;

    Built(const std::string &words, const std::string &more = "", const std::string &font = kFonts[2]) {
        const std::string recipe_text = R"({"materials":{"m":{"gradient":[[1,1,1]]}},"parts":[{"name":"p","material":"m",
            "shape":{"type":"text","font":"fonts/)" + font + R"(","text":")" + words + "\"" + more + "}}]}";
        if (doc.parse(recipe_text.c_str(), recipe_text.size(), &err) &&
            read_recipe(*doc.root(), "examples/models", recipe, &err)) build_pieces(recipe, pieces, &err);
    }
    bool ok() const { return err.empty() && !pieces.empty(); }
    const TriMesh &mesh() const { return pieces[0].high; }
    double low(double V3::*axis) const {
        double v = 1e9;
        for (V3 p : mesh().pos) v = std::min(v, p.*axis);
        return v;
    }
    double high(double V3::*axis) const {
        double v = -1e9;
        for (V3 p : mesh().pos) v = std::max(v, p.*axis);
        return v;
    }
};

double volume(const TriMesh &m) {
    double sum = 0;
    for (size_t t = 0; t < m.idx.size(); t += 3) sum += dot(m.pos[m.idx[t]], cross(m.pos[m.idx[t + 1]], m.pos[m.idx[t + 2]])) / 6;
    return sum;
}

void test_every_letter_is_a_closed_body() {
    for (const char *font : kFonts)
        for (const char *words : { "ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz", "0123456789", "ÄÖÜäöüß&!?.,:-%" }) {
            const Built b(words, R"(,"height":0.3,"depth":0.04,"rim":0.004,"rim_steps":1)", font);
            CHECK(b.ok(), "%s %s: %s", font, words, b.err.c_str());
            if (b.ok()) CHECK(check_mesh(b.mesh()).clean(), "%s %s is not closed", font, words);
        }
}

void test_holes_stay_open() {
    const Built o("O", R"(,"height":1,"depth":0.1)");
    CHECK(o.ok(), "%s", o.err.c_str());
    if (!o.ok()) return;
    const double box = (o.high(&V3::x) - o.low(&V3::x)) * (o.high(&V3::y) - o.low(&V3::y)) * 0.1;
    CHECK(volume(o.mesh()) > 0.2 * box && volume(o.mesh()) < 0.65 * box, "an O fills %.2f of its box", volume(o.mesh()) / box);
}

void test_size_and_place() {
    const Built h("H", R"(,"height":0.5,"depth":0.1)"), left("HH", R"(,"height":0.5,"align":"left")"),
        rows("H\\nH", R"(,"height":0.5,"leading":2)"), wide("HH", R"(,"height":0.5,"align":"left","tracking":1)");
    CHECK(h.ok() && left.ok() && rows.ok() && wide.ok(), "%s%s%s%s", h.err.c_str(), left.err.c_str(), rows.err.c_str(), wide.err.c_str());
    if (!h.ok() || !left.ok() || !rows.ok() || !wide.ok()) return;
    CHECK(std::fabs(h.high(&V3::y) - 0.5) < 0.005 && std::fabs(h.low(&V3::y)) < 0.005, "a capital is %.3f high", h.high(&V3::y));
    CHECK(std::fabs(h.high(&V3::x) + h.low(&V3::x)) < 0.05, "one letter is not in the middle");
    CHECK(left.low(&V3::x) >= 0, "aligned left it begins at %.3f", left.low(&V3::x));
    CHECK(std::fabs(rows.low(&V3::y) + 1) < 0.01, "the second row stands at %.3f, expected -1", rows.low(&V3::y));
    CHECK(std::fabs(wide.high(&V3::x) - left.high(&V3::x) - 0.5) < 0.01, "tracking moved the end by %.3f", wide.high(&V3::x) - left.high(&V3::x));
}

void test_an_arc_lifts_the_middle() {
    const Built flat("HHHHH", R"(,"height":0.3)"), arched("HHHHH", R"(,"height":0.3,"arc":1.5)");
    CHECK(flat.ok() && arched.ok(), "%s%s", flat.err.c_str(), arched.err.c_str());
    if (!flat.ok() || !arched.ok()) return;
    CHECK(arched.low(&V3::y) < flat.low(&V3::y) - 0.1, "the ends hang %.3f lower", flat.low(&V3::y) - arched.low(&V3::y));
    CHECK(check_mesh(arched.mesh()).clean(), "arched letters are not closed");
}

void test_mistakes_are_named() {
    CHECK(!Built("A", "", "missing.ttf").ok(), "a font that is not there was accepted");
    CHECK(!Built(" ").ok(), "words without letters were accepted");
    CHECK(!Built("A", R"(,"depth":0)").ok(), "a depth of 0 was accepted");
}

} // namespace

int main() {
    test_every_letter_is_a_closed_body();
    test_holes_stay_open();
    test_size_and_place();
    test_an_arc_lifts_the_middle();
    test_mistakes_are_named();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
