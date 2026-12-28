// Rust, wet and oil that follow the shape: joints, edges, the foot, and trails that run down
// from them (src/modelling/form.hpp, weathering.hpp).
#include "modelling/asset.hpp"
#include "modelling/form.hpp"
#include "modelling/noise.hpp"
#include "modelling/weathering.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace daimodel;

namespace {

int g_pass = 0, g_fail = 0;
void check(bool ok, const char *what) {
    if (ok) { ++g_pass; return; }
    ++g_fail;
    std::printf("  FAIL %s\n", what);
}

/* A plate four metres high that faces +z, with a rail across it at half its height. */
const char *const BODIES = R"("parts": [
  { "name": "plate", "material": "paint", "shape": { "type": "box", "size": [1, 4, 0.1], "at": [0, 2, 0] } },
  { "name": "rail", "material": "paint", "shape": { "type": "box", "size": [1, 0.04, 0.04], "at": [0, 1, 0.07] } } ])";

bool build(const std::string &material, Model &out, std::string *error, std::vector<Piece> *pieces = nullptr) {
    const std::string text = "{ \"materials\": { \"paint\": " + material + " }, \"bake\": { \"size\": 1024, \"ao_rays\": 0 }, " + BODIES + " }";
    daijson::Document doc;
    if (!doc.parse(text.c_str(), text.size(), error)) return false;
    if (!pieces) return build_model(*doc.root(), "", out, error);
    Recipe recipe;
    if (!read_recipe(*doc.root(), "", recipe, error) || !build_pieces(recipe, *pieces, error)) return false;
    for (Piece &p : *pieces) p.material = nullptr;     /* dies with the recipe */
    return true;
}

void test_form() {
    std::printf("[1] joints, edges, foot\n");
    Model unused;
    std::string error;
    std::vector<Piece> pieces;
    check(build("{}", unused, &error, &pieces), error.c_str());
    TriMesh solid;
    for (const Piece &p : pieces) append(solid, p.high);
    Form form(solid);
    const V3 front = v3(0, 0, 1);
    const Place middle = form.at(v3(0, 1.5, 0.05), front), under = form.at(v3(0, 0.95, 0.05), front);
    const Place side = form.at(v3(0.48, 1.5, 0.05), front);
    check(middle.joint > 1 && middle.edge > 1, "the middle of a plate has neither joint nor edge");
    check(std::fabs(under.joint - 0.03) < 1e-3, "3 cm below the rail");
    check(std::fabs(side.edge - 0.02) < 1e-3, "2 cm from the edge");
    check(side.joint > 1, "an outer edge is no joint");
    check(std::fabs(form.at(v3(0, 0.2, 0.05), front).foot - 0.2) < 1e-6, "the foot is the lowest point");
    check(middle.foot > 100, "it ends in the lower quarter");

    std::printf("[2] trails\n");
    RunStyle style;
    style.length = 0.6;
    form.prepare(style);
    double below = 0, above = 0, behind = 0, further = 0;
    for (double x = -0.4; x < 0.4; x += 0.004) {
        below += form.run(style, v3(x, 0.93, 0.05), front);
        further += form.run(style, v3(x, 0.60, 0.05), front);
        above += form.run(style, v3(x, 1.10, 0.05), front);
        behind += form.run(style, v3(x, 0.93, -0.05), v3(0, 0, -1));
    }
    check(below > 10, "they hang under the rail");
    check(above == 0, "none above it");
    check(behind == 0, "none on the back");
    check(further < 0.7 * below, "fewer and paler further down");
    check(form.run(style, v3(0, 0.3, 0.05), front) == 0, "none lower than their length");
}

/* Mean red minus blue of the plate's front between two heights: rust is red, the paint grey. */
double redness(const Model &m, double from, double to) {
    const Surface &s = m.surfaces[0];
    double sum = 0;
    int count = 0;
    for (size_t t = 0; t < s.mesh.triangle_count(); ++t) {
        const uint32_t *tri = &s.mesh.idx[t * 3];
        for (int i = 0; i < 20000; ++i) {
            const double r = std::sqrt(hash01(uint32_t(i) * 2)), v = hash01(uint32_t(i) * 2 + 1) * r, u = r - v, w = 1 - u - v;
            const V3 p = add(mul(s.mesh.pos[tri[0]], w), add(mul(s.mesh.pos[tri[1]], u), mul(s.mesh.pos[tri[2]], v)));
            if (p.y < from || p.y > to || std::fabs(p.z - 0.05) > 1e-4 || std::fabs(p.x) > 0.4) continue;
            const int x = int((s.mesh.uv[tri[0]][0] * w + s.mesh.uv[tri[1]][0] * u + s.mesh.uv[tri[2]][0] * v) * s.maps.size);
            const int y = int((s.mesh.uv[tri[0]][1] * w + s.mesh.uv[tri[1]][1] * u + s.mesh.uv[tri[2]][1] * v) * s.maps.size);
            const uint8_t *px = &s.maps.base[(size_t(y) * s.maps.size + x) * 4];
            sum += px[0] - px[2];
            ++count;
        }
    }
    return count ? sum / count : -1;
}

void test_rust() {
    std::printf("[3] rust\n");
    const std::string paint = "{ \"color\": 0.5, \"weathered\": [{ \"with\": \"rust\", \"amount\": ";
    Model clean, rusty, again;
    std::string error;
    check(build(paint + "0 }] }", clean, &error), error.c_str());
    check(build(paint + "1 }] }", rusty, &error), error.c_str());
    check(build(paint + "1 }] }", again, &error), error.c_str());
    if (g_fail) return;
    check(std::fabs(redness(clean, 0, 4)) < 1, "an amount of 0 leaves the paint");
    /* further up, trails come down from the upper edge */
    const double joint = redness(rusty, 0.955, 0.98), field = redness(rusty, 2.2, 2.6), trail = redness(rusty, 0.75, 0.88);
    std::printf("  joint %.1f, trails %.1f, open field %.1f\n", joint, trail, field);
    check(joint > 10 && joint > 10 * field, "it sits at the joint, not in the open");
    check(trail > 2 * field, "it runs down from there");
    check(rusty.surfaces[0].maps.base == again.surfaces[0].maps.base, "the same recipe, the same rust");
}

void test_presets() {
    std::printf("[4] presets\n");
    Model m;
    std::string error;
    for (const char *name : { "wet", "oil" })
        check(build("{ \"weathered\": [{ \"with\": \"" + std::string(name) + "\" }] }", m, &error), name);
    check(!build("{ \"weathered\": [{ \"with\": \"glitter\" }] }", m, &error) && error.find("rust, wet, oil") != std::string::npos,
          "an unknown one is refused, naming those there are");
    check(!build("{ \"layers\": [{ \"color\": 1, \"mask\": { \"worn\": { \"joints\": [3, 1] } } }] }", m, &error) &&
          error.find("joints") != std::string::npos, "a joint that reaches too far is refused");
}

} // namespace

int main() {
    test_form();
    test_rust();
    test_presets();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
