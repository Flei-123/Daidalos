// Daidalos - mesh levels of detail and bounds.
//
//   DAI_SHADER_DIR=shaders ./build/test_lod
//
//   [1] bad level lists are refused
//   [2] the drawn level follows the projected size, and the bias moves it
//   [3] destroying the handle frees every level
//   [4] a mesh larger than the unit cube is not culled while it is on screen

#include "daidalos.h"
#include "dai_render.h"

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

static uint32_t triangles_at(dai_renderer *r, dai_mesh mesh, float distance) {
    dai_render_instance inst = dai_render_instance_default();
    inst.mesh = mesh;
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
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
