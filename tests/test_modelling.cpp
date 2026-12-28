// The modelling core: every generator gives a closed mesh, the mesh check finds
// what it claims to find, and the same recipe gives the same bytes. Links only
// libdaidalos_model.a - no renderer, no editor.

#include "dai_gltf.h"
#include "dai_modelling.h"
#include "modelling/asset.hpp"
#include "modelling/levels.hpp"
#include "modelling/shapes.hpp"
#include "modelling/simplify.hpp"
#include "modelling/thin_out.hpp"

#include <algorithm>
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

const char *kSkeleton = R"([
  { "name": "root", "pos": [0, 1, 0], "radius": 0.3 },
  { "name": "neck", "parent": "root", "pos": [0, 1.6, 0.3], "radius": 0.15 },
  { "name": "arm_l", "parent": "root", "pos": [0.6, 1.2, 0], "radius": 0.1 },
  { "name": "hand_l", "parent": "arm_l", "pos": [1.2, 1.3, 0], "radius": 0.06 }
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

TriMesh shape(const std::string &spec) {
    daijson::Document doc;
    TriMesh out;
    std::string err;
    static const Skeleton sk = skeleton();
    if (!parse(doc, spec)) return out;
    CHECK(build_shape(*doc.root(), ShapeContext{ sk }, out, &err), "%s: %s", spec.c_str(), err.c_str());
    return out;
}

void test_skeleton() {
    const Skeleton sk = skeleton();
    const int left = sk.find("hand_l"), right = sk.find("hand_r");
    CHECK(sk.joints.size() == 6, "expected 4 joints plus 2 mirrored, got %zu", sk.joints.size());
    CHECK(left >= 0 && right >= 0, "the mirrored hand is missing");
    if (right < 0) return;
    CHECK(sk.joints[right].pos.x == -sk.joints[left].pos.x, "the twin is not mirrored across x");
    CHECK(sk.joints[sk.joints[right].parent].name == "arm_r", "the twin hangs on the wrong parent");
}

void test_every_shape_is_closed() {
    const char *specs[] = {
        R"({"type":"box","size":[1,1,1],"modifiers":[{"type":"subdivide","level":1}]})",
        R"({"type":"cylinder","size":[1,2,1],"csg":[{"op":"subtract","shape":{"type":"box","size":[0.4,3,0.4]}}]})",
        R"({"type":"loft","path":[[0,0,0],[0,1,0.3],[0,1.5,1]],"radius":[[0,0.3],[1,0.05]]})",
        R"({"type":"loft","path":[[0,0,0],[0,1,0]],"radius":[[0,0.3],[1,0]]})",
        R"({"type":"lathe","profile":[[0,0],[0.5,0.2],[0.2,0.8],[0,1]]})",
        R"({"type":"sdf","cell":0.06,"nodes":[{"shape":"sphere","radius":0.4},
            {"shape":"box","at":[0.3,0,0],"half":[0.2,0.2,0.2],"rotate":[20,30,0]},
            {"shape":"sphere","at":[0,0.4,0],"radius":0.2,"op":"subtract","smooth":0.03}]})",
        R"({"type":"body","cell":0.05})",
        R"({"type":"membrane","ribs":[["arm_l","hand_l"],["arm_l",[0.8,0.6,-0.4]]]})",
        R"({"type":"scatter","element":"needle","path":[[0,0,0],[0,1,0]],"count":12})",
        R"({"type":"scatter","element":"cone","path":["arm_l","hand_l"],"count":5})",
        R"({"type":"scatter","element":"leaf","path":[[0,0,0],[1,0,0]],"count":5})",
    };
    for (const char *spec : specs) {
        const TriMesh m = shape(spec);
        const CheckReport r = check_mesh(m);
        CHECK(!m.empty() && r.open_edges == 0 && r.nonmanifold_edges == 0 && r.flipped_edges == 0,
              "%s: %zu tris, %zu open, %zu non manifold, %zu flipped", spec, r.triangles, r.open_edges,
              r.nonmanifold_edges, r.flipped_edges);
    }
}

double volume_of(const TriMesh &m) {
    double six = 0;
    for (size_t i = 0; i + 2 < m.idx.size(); i += 3)
        six += dot(m.pos[m.idx[i]], cross(m.pos[m.idx[i + 1]], m.pos[m.idx[i + 2]]));
    return six / 6;
}

// A porthole: the cylinder stands along y, so an unturned cut through a wall is a slot with corners.
void test_a_turned_cut_is_round() {
    const TriMesh wall = shape(R"({"type":"box","size":[2,2,0.1],"csg":[{"op":"subtract","rotate":[90,0,0],
        "shape":{"type":"cylinder","size":[0.4,0.5,0.4],"segments":40}}]})");
    const double disc = 0.5 * 40 * 0.2 * 0.2 * std::sin(6.283185307179586 / 40);
    CHECK(std::fabs(volume_of(wall) - (0.4 - disc * 0.1)) < 1e-4, "the hole took %f, a disc is %f",
          0.4 - volume_of(wall), disc * 0.1);
    CHECK(check_mesh(wall).open_edges == 0, "the wall around the hole is not closed");
}

void test_check_finds_defects() {
    TriMesh box = shape(R"({"type":"box","size":[1,1,1]})");
    TriMesh holed = box;
    holed.idx.resize(holed.idx.size() - 3);
    const CheckReport h = check_mesh(holed);
    CHECK(h.open_edges == 3 && h.holes.size() == 1, "one missing triangle: %zu open, %zu holes",
          h.open_edges, h.holes.size());
    CHECK(!h.holes.empty() && std::fabs(length(h.holes[0].centre)) > 0.3, "the hole has no location on the box");

    TriMesh fan = box;
    fan.pos.push_back(v3(2, 2, 2));
    fan.idx.insert(fan.idx.end(), { fan.idx[0], fan.idx[1], uint32_t(fan.pos.size() - 1) });
    CHECK(check_mesh(fan).nonmanifold_edges == 1, "a third face on an edge was not reported");

    TriMesh quad;
    quad.pos = { v3(0, 0, 0), v3(1, 0, 0), v3(0, 1, 0) };
    quad.uv = { Uv{ { 0, 0 } }, Uv{ { 1, 0 } }, Uv{ { 0, 0.05f } } };
    quad.idx = { 0, 1, 2 };
    const CheckReport s = check_mesh(quad);
    CHECK(s.stretched_triangles == 1 && !s.stretched.empty() && s.stretched[0].ratio > 19,
          "a 20:1 stretched UV was not reported");
    CHECK(to_json(s).find("\"stretched_uv_triangles\":1") != std::string::npos, "the report JSON lacks the count");

    quad.uv = { Uv{ { 0.5f, 0 } }, Uv{ { 0.5f, 0.5f } }, Uv{ { 0.5f, 1 } } };
    const CheckReport c = check_mesh(quad);
    CHECK(c.collapsed_uv_triangles == 1 && c.stretched_triangles == 0 && c.collapsed_uv_at.size() == 1,
          "a UV mapping without area was not reported as collapsed");
}

void test_simplify() {
    const TriMesh fine = shape(R"({"type":"sdf","cell":0.03,"nodes":[{"shape":"sphere","radius":0.5},
        {"shape":"capsule","a":[0,0,0],"b":[1,0.4,0],"radius":0.15}]})");
    const TriMesh coarse = simplify(fine, 500);
    const CheckReport r = check_mesh(coarse);
    CHECK(fine.triangle_count() > 4000 && coarse.triangle_count() <= 520, "budget missed: %zu -> %zu",
          fine.triangle_count(), coarse.triangle_count());
    CHECK(r.clean(), "simplifying opened the mesh: %zu open, %zu non manifold", r.open_edges, r.nonmanifold_edges);
}

/* A row of needles that get smaller towards the end, like the top of a tree:
 * the coarse level must keep some everywhere and cover about the same area. */
void test_thin_out() {
    const int count = 400;
    TriMesh row;
    for (int i = 0; i < count; ++i) {
        const double x = i * 0.1, size = 0.3 - 0.25 * i / count;
        TriMesh needle;
        needle.pos = { v3(x, 0, 0), v3(x + 0.05, 0, 0), v3(x, size, 0) };
        needle.nrm.assign(3, v3(0, 0, 1));
        needle.idx = { 0, 1, 2 };
        append(row, needle);
    }
    CHECK(is_cloud(row) && !is_cloud(shape(R"({"type":"sdf","cell":0.1,"nodes":[{"shape":"sphere","radius":0.5}]})")),
          "foliage is told apart from a solid wrongly");
    const TriMesh coarse = thin_out(row, 100);
    CHECK(coarse.triangle_count() >= 98 && coarse.triangle_count() <= 102, "%zu triangles kept, wanted 100",
          coarse.triangle_count());
    double area[2] = { 0, 0 };
    for (size_t t = 0; t < row.triangle_count(); ++t) area[0] += length(face_normal(row, t));
    for (size_t t = 0; t < coarse.triangle_count(); ++t) area[1] += length(face_normal(coarse, t));
    CHECK(std::fabs(area[1] / area[0] - 1) < 0.05, "the covered area changed from %f to %f", area[0], area[1]);
    size_t at_the_end = 0;
    for (const V3 &p : coarse.pos) at_the_end += p.x > count * 0.09;
    CHECK(at_the_end >= 24, "the small needles at the end are gone: %zu vertices left", at_the_end);
}

/* Cards of leaves a fifth of the crown long: too large to be needles, too simple to
 * be collapsed. Coarser levels leave cards out and never grow one past the crown. */
void test_thin_out_cards() {
    const int count = 300;
    TriMesh crown;
    for (int i = 0; i < count; ++i) {
        const double turn = i * 2.4, up = 8.0 * i / count;
        const V3 at = v3(3 * std::cos(turn), up, 3 * std::sin(turn));
        TriMesh card;
        card.pos = { at, add(at, v3(1.5, 0, 0)), add(at, v3(1.5, 1.5, 0)), add(at, v3(0, 1.5, 0)) };
        card.nrm.assign(4, v3(0, 0, 1));
        card.idx = { 0, 1, 2, 0, 2, 3 };
        append(crown, card);
    }
    const TriMesh coarse = coarser(crown, 60);
    CHECK(coarse.triangle_count() <= 60 && coarse.triangle_count() >= 56, "%zu triangles kept, wanted 60",
          coarse.triangle_count());
    V3 lo, hi, coarse_lo, coarse_hi;
    bounds(crown, &lo, &hi);
    bounds(coarse, &coarse_lo, &coarse_hi);
    const double grown = length(sub(coarse_hi, coarse_lo)) / length(sub(hi, lo));
    CHECK(grown < 1.35 && grown > 0.9, "the crown changed its size by a factor of %.2f", grown);
}

/* A quad facing +z whose u or v axis runs upward, baked with a height that
 * rises with y: the stored normal must lean against the rise, in the glTF
 * convention (red = +u, green = up in the picture = -v). */
void bake_slope(bool u_is_up, int *red, int *green) {
    TriMesh low;
    low.pos = { v3(0, 0, 0), v3(1, 0, 0), v3(1, 1, 0), v3(0, 1, 0) };
    low.nrm.assign(4, v3(0, 0, 1));
    if (u_is_up) low.uv = { Uv{ { 0, 0 } }, Uv{ { 0, 1 } }, Uv{ { 1, 1 } }, Uv{ { 1, 0 } } };
    else low.uv = { Uv{ { 0, 1 } }, Uv{ { 1, 1 } }, Uv{ { 1, 0 } }, Uv{ { 0, 0 } } };
    low.idx = { 0, 1, 2, 0, 2, 3 };
    Material mat;
    auto step = std::make_shared<Texture>();
    step->levels.resize(1);
    step->levels[0].height.flat[0] = 0.6f;
    step->levels[0].relief_m = 1;
    Layer slope;
    slope.texture = step;
    slope.mask.height = true;
    mat.layers.push_back(slope);
    const Bvh high(low);
    const std::vector<uint32_t> source_of(2, 0);
    const std::vector<BakeSource> sources{ { &high, &mat } };
    BakeInput in;
    in.low = &low;
    in.source_of = &source_of;
    in.sources = &sources;
    in.size = 32;
    in.ao_rays = 0;
    const Maps maps = bake(in);
    const size_t middle = (16 * 32 + 16) * 4;
    *red = maps.normal[middle];
    *green = maps.normal[middle + 1];
}

void test_normal_map_convention() {
    int red = 0, green = 0;
    bake_slope(false, &red, &green);
    CHECK(green < 100 && std::abs(red - 128) < 4, "height rising upward in the picture: r %d g %d", red, green);
    bake_slope(true, &red, &green);
    CHECK(red < 100 && std::abs(green - 128) < 4, "height rising along u: r %d g %d", red, green);
}

std::string small_creature() {
    return std::string(R"({"name":"critter","skeleton":)") + kSkeleton + R"(,
      "materials":{"hide":{"color":[0.3,0.4,0.2],"layers":[{"texture":"dragon_scales","tile":0.3}]},
                   "bone":{"gradient":[[0.4,0.3,0.2],[0.9,0.9,0.8]]}},
      "parts":[
        {"name":"body","material":"hide","triangles":600,"shape":{"type":"body","cell":0.05},
         "displace":[{"pattern":"fbm","scale":0.3,"amount":0.02}]},
        {"name":"fin","material":"hide","mirror":true,
         "shape":{"type":"membrane","ribs":[["arm_l","hand_l"],["arm_l",[0.8,0.6,-0.4]]]}},
        {"name":"claw","material":"bone","mirror":true,"rigid":"hand_l",
         "shape":{"type":"loft","path":[[1.2,1.3,0],[1.4,1.3,0]],"radius":[[0,0.04],[1,0]]}}
      ],
      "clips":[{"name":"wave","duration":1,"tracks":[{"joint":"arm_l","wave":{"axis":[0,0,1],"degrees":30}}]}],
      "bake":{"size":128,"ao_rays":4},"lods":[0.5]})";
}

void test_model_skin_and_clips() {
    daijson::Document doc;
    Model model;
    std::string err;
    if (!parse(doc, small_creature())) return;
    CHECK(build_model(*doc.root(), "", model, &err), "%s", err.c_str());
    CHECK(model.surfaces.size() == 2, "expected a baked and a gradient surface, got %zu", model.surfaces.size());
    if (model.surfaces.size() != 2) return;
    bool normalised = true;
    for (const Surface &s : model.surfaces)
        for (const Weights &w : s.mesh.skin)
            normalised = normalised && std::fabs(w.weight[0] + w.weight[1] + w.weight[2] + w.weight[3] - 1) < 1e-4f;
    CHECK(normalised, "skin weights do not sum to one");

    /* the mirrored rigid claw follows the mirrored joint */
    const Surface &claws = model.surfaces[1];
    const int left = model.skeleton.find("hand_l"), right = model.skeleton.find("hand_r");
    bool sided = !claws.mesh.skin.empty();
    for (size_t i = 0; i < claws.mesh.skin.size(); ++i)
        sided = sided && claws.mesh.skin[i].joint[0] == (claws.mesh.pos[i].x > 0 ? left : right);
    CHECK(sided, "a mirrored rigid part follows the wrong hand");

    CHECK(model.clips.size() == 1 && model.clips[0].tracks.size() == 2, "the clip was not mirrored");
    if (model.clips.size() == 1 && model.clips[0].tracks.size() == 2) {
        const Track &a = model.clips[0].tracks[0], &b = model.clips[0].tracks[1];
        const size_t quarter = a.times.size() / 4 * 4 + 2;   /* z of a quaternion */
        CHECK(a.values[quarter] > 0.1f && std::fabs(a.values[quarter] + b.values[quarter]) < 1e-5f,
              "the two arms do not mirror: %f %f", a.values[quarter], b.values[quarter]);
    }
    CHECK(model.lods.size() == 1, "the LOD level is missing");
}

std::vector<uint8_t> file_bytes(const std::string &path) {
    std::vector<uint8_t> out;
    if (FILE *f = std::fopen(path.c_str(), "rb")) {
        uint8_t chunk[4096];
        size_t n;
        while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) out.insert(out.end(), chunk, chunk + n);
        std::fclose(f);
    }
    return out;
}

bool contains(const std::vector<uint8_t> &bytes, const std::string &text) {
    return std::search(bytes.begin(), bytes.end(), text.begin(), text.end()) != bytes.end();
}

void test_same_recipe_same_bytes() {
    const std::string recipe = small_creature();
    const std::string paths[2] = { "build/modelling_a.glb", "build/modelling_b.glb" };
    char err[256] = { 0 };
    for (const std::string &path : paths) {
        char *report = nullptr;
        const dai_result res = dai_modelling_build(recipe.c_str(), recipe.size(), "", path.c_str(), &report,
                                                   err, sizeof(err));
        CHECK(res == DAI_OK && report, "build failed: %s", err);
        dai_modelling_free(report);
    }
    const std::vector<uint8_t> a = file_bytes(paths[0]), b = file_bytes(paths[1]);
    CHECK(!a.empty() && a == b, "two builds differ (%zu / %zu bytes)", a.size(), b.size());
    CHECK(contains(a, "\"MSFT_lod\":{\"ids\":["), "the file carries no levels of detail");
    CHECK(file_bytes("build/modelling_a.lod1.glb").empty(), "levels of detail went to a file of their own");

    char *report = nullptr;
    CHECK(dai_modelling_check_file(paths[0].c_str(), &report, err, sizeof(err)) == DAI_OK, "%s", err);
    CHECK(report && std::string(report).find("\"open_edges\":0") != std::string::npos, "the file check failed");
    const std::string text = report ? report : "";
    size_t meshes = 0;
    for (size_t at = text.find("\"check\":"); at != std::string::npos; at = text.find("\"check\":", at + 1)) ++meshes;
    CHECK(meshes == 2, "the check saw %zu meshes, levels of detail are not meshes of their own", meshes);
    dai_modelling_free(report);
    for (const std::string &path : paths) std::remove(path.c_str());
}

void test_a_glowing_texture_reaches_the_file() {
    const char *lava = R"({"daitex":1,"resolution":16,"nodes":[{"id":"c","type":"const","rgb":[1,0.4,0]}],
                           "out":{"base_color":"c","emissive":"c"}})";
    FILE *f = std::fopen("build/lava.daitex", "wb");
    CHECK(f && std::fputs(lava, f) >= 0 && std::fclose(f) == 0, "cannot write build/lava.daitex");
    const std::string recipe = R"({"materials":{"m":{"layers":[{"texture":"lava.daitex"}]}},
        "parts":[{"material":"m","shape":{"type":"box"}}],"bake":{"size":64,"ao_rays":0}})";
    char err[256] = { 0 };
    CHECK(dai_modelling_build(recipe.c_str(), recipe.size(), "build", "build/lava.glb", nullptr, err,
                              sizeof(err)) == DAI_OK, "%s", err);
    CHECK(contains(file_bytes("build/lava.glb"), "\"emissiveTexture\""), "the glow did not reach the glTF material");
    std::remove("build/lava.daitex");
    std::remove("build/lava.glb");
}

void test_bad_recipes_are_refused() {
    const char *bad[] = {
        R"({"parts":[]})",
        R"({"parts":[{"shape":{"type":"blob"}}]})",
        R"({"parts":[{"material":"nope","shape":{"type":"box"}}]})",
        R"({"materials":{"m":{"emissive":[1,1,1]}},"parts":[{"material":"m","shape":{"type":"box"}}]})",
        R"({"materials":{"m":{"layers":[{"pattern":"scales"}]}},"parts":[{"material":"m","shape":{"type":"box"}}]})",
        R"({"materials":{"m":{"layers":[{"texture":"nope"}]}},"parts":[{"material":"m","shape":{"type":"box"}}]})",
        R"({"parts":[{"shape":{"type":"box"}}],"lods":[0.2,0.5]})",
        "not json",
    };
    for (const char *recipe : bad) {
        char err[256] = { 0 };
        const dai_result res = dai_modelling_build(recipe, std::strlen(recipe), "", "build/never.glb", nullptr,
                                                   err, sizeof(err));
        CHECK(res != DAI_OK && err[0], "accepted a broken recipe: %s", recipe);
    }
}

} // namespace

int main() {
    test_skeleton();
    test_every_shape_is_closed();
    test_a_turned_cut_is_round();
    test_check_finds_defects();
    test_simplify();
    test_thin_out();
    test_thin_out_cards();
    test_normal_map_convention();
    test_model_skin_and_clips();
    test_same_recipe_same_bytes();
    test_a_glowing_texture_reaches_the_file();
    test_bad_recipes_are_refused();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
