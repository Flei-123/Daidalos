// Daidalos - geometry reaches the card in portions while a loading picture is up
// (src/rhi_vulkan_upload.cpp): a frame that carried a whole scene at once stood for a
// third of a second.
//
//   DAI_SHADER_DIR=shaders ./build/test_upload_portions

#include "dai_render.h"

#include <cstdio>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const size_t PORTION = 16u << 20;       // LOADING_UPLOAD_PORTION
const uint32_t VERTICES = 1500000;      // several portions of them

void loading_pictures_take_portions(dai_renderer *r) {
    std::vector<dai_vertex> vertices(VERTICES);
    const uint32_t indices[3] = { 0, 1, 2 };
    CHECK(dai_render_mesh_create(r, vertices.data(), VERTICES, indices, 3) != DAI_MESH_BOX, "%s", dai_render_last_error(r));
    size_t left = dai_render_uploads_pending(r);
    CHECK(left > 2 * PORTION, "only %zu bytes wait", left);
    int pictures = 0;
    while (left && pictures < 100) {
        CHECK(dai_render_loading_picture(r, 0.5f, 0.0f) == DAI_OK, "%s", dai_render_last_error(r));
        const size_t now = dai_render_uploads_pending(r);
        CHECK(now < left && left - now <= PORTION, "one picture took %zu bytes", left - now);
        left = now;
        ++pictures;
    }
    CHECK(!left, "%zu bytes never arrived", left);
}

// The same without anybody to show a picture to: the drain must not depend on one.
void steps_drain_without_a_picture(dai_renderer *r) {
    std::vector<dai_vertex> vertices(VERTICES);
    const uint32_t indices[3] = { 0, 1, 2 };
    CHECK(dai_render_mesh_create(r, vertices.data(), VERTICES, indices, 3) != DAI_MESH_BOX, "%s", dai_render_last_error(r));
    int steps = 1;
    while (dai_render_uploads_step(r) && steps < 100) ++steps;
    CHECK(steps > 1 && !dai_render_uploads_pending(r), "%d steps left %zu bytes", steps, dai_render_uploads_pending(r));
}

}  // namespace

int main() {
    char err[256] = { 0 };
    const dai_render_desc desc{ 160, 90, 0, 512, 0, 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 1; }
    loading_pictures_take_portions(r);
    steps_drain_without_a_picture(r);
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
