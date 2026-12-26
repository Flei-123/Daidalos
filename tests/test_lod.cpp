// Daidalos - mesh levels of detail and bounds.
//
//   DAI_SHADER_DIR=shaders ./build/test_lod
//
//   [1] bad level lists are refused
//   [2] the drawn level follows the projected size, and the bias moves it
//   [3] destroying the handle frees every level
//   [4] a mesh larger than the unit cube is not culled while it is on screen
//   [5] shadow maps are reused while no caster moves, and redrawn when one does,
//       also when only its pose moves
//   [6] a caster far towards the sun is not culled out of the shadow maps
//   [7] levels inside a .glb arrive as levels, not as extra meshes
//   [8] a map of the sun shows nothing finer than its texels, and still a shadow
//   [9] a caster behind the camera is drawn when its shadow falls into the picture, not otherwise
//  [10] the mirror of the water is as coarse as its smaller picture allows
//  [11] a level where a part is gone costs no draw call, single or scattered

#include "daidalos.h"
#include "dai_render.h"
#include "dai_scatter.h"

#include "dai_gltf_scene.hpp"

#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

struct Grid {
    std::vector<dai_vertex> verts;
    std::vector<uint32_t> idx;
};

// A flat n x n grid in XY facing +Z, half extent `half`: 2*n*n triangles, so
// every level is told apart by its triangle count alone.
static Grid make_grid(uint32_t n, float half) {
    Grid g;
    for (uint32_t y = 0; y <= n; ++y)
        for (uint32_t x = 0; x <= n; ++x) {
            dai_vertex v = {};
            v.position = { half * (2.0f * x / n - 1.0f), half * (2.0f * y / n - 1.0f), 0.0f };
            v.normal = { 0, 0, 1 };
            g.verts.push_back(v);
        }
    for (uint32_t y = 0; y < n; ++y)
        for (uint32_t x = 0; x < n; ++x) {
            uint32_t a = y * (n + 1) + x, b = a + 1, c = a + n + 1, d = c + 1;
            for (uint32_t i : { a, b, d, a, d, c }) g.idx.push_back(i);
        }
    return g;
}

static dai_mesh_lod_level level_of(const Grid &g, float screen) {
    return { g.verts.data(), (uint32_t)g.verts.size(), g.idx.data(), (uint32_t)g.idx.size(), screen };
}

static uint32_t triangles_at(dai_renderer *r, dai_mesh mesh, float distance, bool skinned = false) {
    const float rest[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    dai_render_instance inst = dai_render_instance_default();
    inst.mesh = mesh;
    if (skinned) { dai_render_joints(r, rest, 1); inst.joint_count = 1; }
    dai_render_camera(r, { 0, 0, distance }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.1f, 500.0f);
    dai_render_frame(r, &inst, 1);
    return dai_render_last_triangles(r);
}

static void check_selection(dai_renderer *r) {
    Grid fine = make_grid(8, 1.0f), mid = make_grid(4, 1.0f), coarse = make_grid(1, 1.0f);
    dai_mesh_lod_level wrong[3] = { level_of(fine, 0), level_of(mid, 0.1f), level_of(coarse, 0.3f) };
    CHECK(dai_render_mesh_create_lods(r, wrong, 3) == DAI_MESH_BOX, "increasing thresholds accepted");
    CHECK(dai_render_mesh_create_lods(r, wrong, 0) == DAI_MESH_BOX, "empty list accepted");

    uint32_t live = dai_render_mesh_live(r);
    dai_mesh_lod_level levels[3] = { level_of(fine, 0), level_of(mid, 0.3f), level_of(coarse, 0.05f) };
    dai_mesh m = dai_render_mesh_create_lods(r, levels, 3);
    CHECK(m >= DAI_MESH_BUILTIN_COUNT, "create failed");

    uint32_t near_tris = triangles_at(r, m, 4.0f);
    uint32_t mid_tris  = triangles_at(r, m, 15.0f);
    uint32_t far_tris  = triangles_at(r, m, 80.0f);
    CHECK(near_tris == 128, "near %u", near_tris);
    CHECK(mid_tris == 32, "mid %u", mid_tris);
    CHECK(far_tris == 2, "far %u", far_tris);

    dai_render_lod_bias(r, 4.0f);
    CHECK(triangles_at(r, m, 4.0f) == 32, "bias did not switch earlier");
    dai_render_lod_bias(r, 1.0f);

    dai_render_mesh_destroy(r, m);
    CHECK(dai_render_mesh_live(r) == live, "levels leaked: %u live, expected %u", dai_render_mesh_live(r), live);
}

// Draw calls of the picture alone: the first frame of a view may also redraw maps of the sun.
static uint32_t resting_draws(dai_renderer *r, const dai_render_instance *inst, uint32_t count, float distance) {
    dai_render_camera(r, { 0, 0, distance }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.1f, 500.0f);
    for (int i = 0; i < 2; ++i) dai_render_frame(r, inst, count);
    return dai_render_last_draws(r);
}

static void check_vanished_level(dai_renderer *r) {
    const Grid twigs = make_grid(4, 1.0f), gone = make_grid(1, 0.0f);
    const dai_mesh_lod_level levels[2] = { level_of(twigs, 0), level_of(gone, 0.05f) };
    dai_render_part part{};
    part.mesh = dai_render_mesh_create_lods(r, levels, 2);
    part.rotation = { 0, 0, 0, 1 };
    part.scale = { 1, 1, 1 };
    dai_render_instance single = dai_render_instance_default();
    single.mesh = part.mesh;
    dai_scatter_place place{};
    place.scale = place.width = 1;
    dai_scatter_desc wood{};
    wood.places = &place; wood.count = 1;
    wood.parts = &part;   wood.part_count = 1;

    const float close = 4.0f, away = 80.0f;
    const uint32_t empty = resting_draws(r, nullptr, 0, close);
    CHECK(resting_draws(r, &single, 1, close) == empty + 1, "close: %u draws, empty %u", dai_render_last_draws(r), empty);
    CHECK(resting_draws(r, &single, 1, away) == empty, "gone: %u draws, empty %u", dai_render_last_draws(r), empty);
    dai_render_scatter_create(r, &wood);
    CHECK(resting_draws(r, nullptr, 0, close) == empty + 1, "scattered, close: %u draws, empty %u", dai_render_last_draws(r), empty);
    CHECK(resting_draws(r, nullptr, 0, away) == empty, "scattered, gone: %u draws, empty %u", dai_render_last_draws(r), empty);
}

static void check_large_mesh_bounds(dai_renderer *r) {
    Grid big = make_grid(2, 50.0f);
    dai_render_instance inst = dai_render_instance_default();
    inst.mesh = dai_render_mesh_create(r, big.verts.data(), (uint32_t)big.verts.size(),
                                       big.idx.data(), (uint32_t)big.idx.size());
    inst.position = { 40, 0, 0 };      // origin outside the view, geometry inside it
    dai_render_camera(r, { 0, 0, 10 }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.1f, 500.0f);
    dai_render_frame(r, &inst, 1);
    CHECK(dai_render_last_visible(r) == 1, "large mesh culled while on screen");
}

static void check_levels_from_file(dai_renderer *r) {
    const char *path = "build/test_lod_levels.glb";
    const uint32_t sizes[3] = { 16, 8, 2 };
    Grid grids[3];
    daigltf::Scene scene;
    for (int i = 0; i < 3; ++i) {
        grids[i] = make_grid(sizes[i], 1.0f);
        daigltf::Primitive p;
        p.vertices = grids[i].verts.data(); p.vertex_count = (uint32_t)grids[i].verts.size();
        p.indices = grids[i].idx.data();    p.index_count = (uint32_t)grids[i].idx.size();
        scene.meshes.push_back({ "grid", { p } });
        daigltf::Node node;
        node.name = "grid"; node.mesh = i;
        scene.nodes.push_back(node);
    }
    scene.nodes[0].lods = { 1, 2 };
    scene.nodes[0].lod_screen = { 0.5f, 0.1f };
    std::string error;
    CHECK(daigltf::write_glb(path, scene, &error), "write: %s", error.c_str());
    char err[256] = {0};
    dai_model *model = dai_gltf_load(r, path, err, sizeof(err));
    std::remove(path);
    CHECK(model, "load: %s", err);
    if (!model) return;
    CHECK(dai_model_node_count(model) == 1, "%u pieces are drawn, expected 1", dai_model_node_count(model));
    CHECK(dai_model_get_info(model).triangles == 512, "%u triangles reported", dai_model_get_info(model).triangles);
    const dai_mesh mesh = dai_model_node_at(model, 0)->mesh;
    const uint32_t near = triangles_at(r, mesh, 3), mid = triangles_at(r, mesh, 10), far = triangles_at(r, mesh, 60);
    CHECK(near == 512 && mid == 128 && far == 8, "levels drawn: %u, %u, %u triangles", near, mid, far);
    CHECK(triangles_at(r, mesh, 10, true) == mid, "a skinned mesh switches at another distance than a rigid one");
    dai_model_release(r, model);
}

// Looking down at a floor with the sun overhead: a block high above the camera
// is far outside the light's box, yet its shadow lands in the middle.
static void check_high_caster(dai_renderer *r) {
    dai_render_instance inst[2] = { dai_render_instance_default(), dai_render_instance_default() };
    inst[0].mesh = DAI_MESH_PLANE;
    inst[0].scale = { 20, 1, 20 };
    inst[1].position = { 0, 400, 0 };
    inst[1].scale = { 4, 4, 4 };
    dai_render_sun(r, { 0, 1, 0.001f }, { 1, 1, 1 }, 3.0f);
    dai_render_camera(r, { 0, 12, 0.01f }, { 0, 0, 0 }, { 0, 0, -1 }, 60.0f, 0.1f, 100.0f);
    std::vector<uint8_t> px((size_t)160 * 90 * 4);
    auto centre = [&](uint32_t count) {
        dai_render_frame(r, inst, count);
        dai_render_readback(r, px.data(), px.size());
        return (int)px[((size_t)45 * 160 + 80) * 4];
    };
    int lit = centre(1), shaded = centre(2);
    CHECK(shaded < lit - 30, "no shadow from the high caster: %d, lit %d", shaded, lit);
}

static void check_shadow_cache() {
    dai_render_desc desc = {};
    desc.width = 160; desc.height = 90; desc.msaa = 1; desc.shadow_size = 256;
    char err[256] = {0};
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    CHECK(r, "renderer: %s", err);
    if (!r) return;
    dai_render_instance inst = dai_render_instance_default();
    auto draws = [&]() {
        dai_render_frame(r, &inst, 1);
        return dai_render_last_draws(r);    // counts the redrawn cascades too
    };
    uint32_t first = draws(), still = draws();
    inst.position.x += 5.0f;     // more than a texel of the widest map
    uint32_t moved = draws();
    CHECK(still < first, "shadow maps redrawn although nothing moved: %u, %u", first, still);
    CHECK(moved == first, "a moved caster kept the old shadow: %u, expected %u", moved, first);
    float pose[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    inst.joint_count = 1;
    dai_render_joints(r, pose, 1);
    first = draws(), still = draws();
    pose[12] = 5.0f;
    dai_render_joints(r, pose, 1);
    moved = draws();
    CHECK(still < first, "shadow maps redrawn although the pose rests: %u, %u", first, still);
    CHECK(moved == first, "a new pose kept the old shadow: %u, expected %u", moved, first);
    check_high_caster(r);
    dai_render_destroy(r);
}

// Triangles in the maps of the sun when one plate stands before the camera and the maps
// reach `extent` metres.
static uint32_t shadow_triangles(float size, float extent) {
    dai_render_desc desc = {};
    desc.width = 160; desc.height = 90; desc.msaa = 1; desc.shadow_size = 1024;
    dai_renderer *r = dai_render_create(&desc, nullptr, 0);
    const Grid fine = make_grid(16, 1.0f), coarse = make_grid(2, 1.0f);
    const dai_mesh_lod_level levels[2] = { level_of(fine, 0), level_of(coarse, 0.1f) };
    dai_render_sun(r, { 0.2f, 1.0f, 0.3f }, { 1, 1, 1 }, 1.0f);
    dai_render_shadow_extent(r, extent);
    dai_render_instance inst = dai_render_instance_default();
    inst.mesh = dai_render_mesh_create_lods(r, levels, 2);
    inst.scale = { size, size, size };
    dai_render_camera(r, { 0, 0, 3 * size }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.01f, 10.0f);
    dai_render_frame(r, &inst, 1);
    const uint32_t seen = dai_render_last_triangles(r), cast = dai_render_last_shadow_triangles(r);
    CHECK(seen == 2 * 16 * 16, "the picture itself lost detail: %u triangles", seen);
    dai_render_destroy(r);
    return cast;
}

static void check_shadow_detail() {
    const uint32_t FINE = 2 * 16 * 16, COARSE = 2 * 2 * 2;
    const uint32_t MAPS = 2;    // the nearest one ends before the plate and leaves it out
    const uint32_t near_maps = shadow_triangles(1.0f, 2.0f);
    CHECK(near_maps == MAPS * FINE, "the close maps show the plate otherwise than the picture: %u triangles", near_maps);
    const uint32_t wide_maps = shadow_triangles(1.0f, 60.0f);
    CHECK(wide_maps >= COARSE && wide_maps < FINE, "maps with coarse texels draw %u triangles", wide_maps);
    const uint32_t speck = shadow_triangles(0.02f, 120.0f);
    CHECK(speck == 0, "something smaller than a texel is drawn into the maps: %u", speck);
}

// Triangles in the maps of the sun for a box ten metres behind the camera.
static uint32_t from_behind(dai_renderer *r, dai_vec3 sun) {
    dai_render_sun(r, sun, { 1, 1, 1 }, 1.0f);
    dai_render_instance inst = dai_render_instance_default();
    inst.position = { 0, 4, 10 };
    dai_render_camera(r, { 0, 2, 0 }, { 0, 2, -1 }, { 0, 1, 0 }, 60.0f, 0.1f, 100.0f);
    dai_render_frame(r, &inst, 1);
    return dai_render_last_shadow_triangles(r);
}

static void check_shadow_receivers() {
    dai_render_desc desc = {};
    desc.width = 160; desc.height = 90; desc.msaa = 1; desc.shadow_size = 1024;
    dai_renderer *r = dai_render_create(&desc, nullptr, 0);
    const uint32_t into = from_behind(r, { 0, 0.3f, 1 }), away = from_behind(r, { 0, 0.3f, -1 });
    CHECK(into > 0, "a shadow that falls into the picture has no caster");
    CHECK(away == 0, "a caster whose shadow leads away is drawn: %u triangles", away);
    dai_render_destroy(r);
}

// Triangles of a plate above a lake, in the picture and in the water, where it is just
// large enough for its fine level.
static void check_mirror_detail() {
    const uint32_t FINE = 2 * 16 * 16, COARSE = 2 * 2 * 2;
    dai_render_desc desc = {};
    desc.width = 160; desc.height = 90; desc.msaa = 1; desc.shadow_size = 1024;
    dai_renderer *r = dai_render_create(&desc, nullptr, 0);
    const Grid fine = make_grid(16, 1.0f), coarse = make_grid(2, 1.0f);
    const dai_mesh_lod_level levels[2] = { level_of(fine, 0), level_of(coarse, 0.2f) };
    const dai_mesh mesh = dai_render_mesh_create_lods(r, levels, 2);
    dai_water_desc water = {};
    water.level = -2;
    water.min_x = water.min_z = -100; water.max_x = water.max_z = 100;
    dai_render_water(r, &water);
    dai_render_quality(r, DAI_QUALITY_HIGH);
    CHECK(triangles_at(r, mesh, 9.0f) == FINE, "the picture itself lost detail");
    CHECK(dai_render_last_mirror_triangles(r) == COARSE, "a mirror of half the lines draws %u triangles", dai_render_last_mirror_triangles(r));
    dai_render_quality(r, DAI_QUALITY_ULTRA);
    triangles_at(r, mesh, 9.0f);
    CHECK(dai_render_last_mirror_triangles(r) == FINE, "a mirror with all lines draws %u triangles", dai_render_last_mirror_triangles(r));
    dai_render_water(r, nullptr);
    triangles_at(r, mesh, 9.0f);
    CHECK(dai_render_last_mirror_triangles(r) == 0, "triangles in a mirror without water");
    dai_render_destroy(r);
}

int main() {
    char err[256] = {0};
    dai_render_desc desc = {};
    desc.width = 160; desc.height = 90; desc.msaa = 1; desc.shadow_size = -1;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED: no Vulkan device (%s)\n0 passed, 0 failed\n", err);
        return 0;
    }
    check_selection(r);
    check_large_mesh_bounds(r);
    check_levels_from_file(r);
    check_vanished_level(r);
    dai_render_destroy(r);
    check_shadow_cache();
    check_shadow_detail();
    check_shadow_receivers();
    check_mirror_detail();
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
