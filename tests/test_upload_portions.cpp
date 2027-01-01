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

const int WIDTH = 160, HEIGHT = 90;

uint32_t middle_pixel(dai_renderer *r, dai_mesh mesh, uint32_t count = 1) {
    dai_render_instance thing{};
    thing.rotation.w = 1.0f;
    thing.scale = { 1.0f, 1.0f, 1.0f };
    thing.color = { 1.0f, 0.1f, 0.1f };
    thing.emissive = 1.0f;
    thing.roughness = 1.0f;
    thing.mesh = mesh;
    std::vector<uint8_t> rgba(WIDTH * HEIGHT * 4);
    CHECK(dai_render_frame(r, &thing, count) == DAI_OK && dai_render_readback(r, rgba.data(), rgba.size()) == DAI_OK,
          "%s", dai_render_last_error(r));
    const uint8_t *p = rgba.data() + (HEIGHT / 2 * WIDTH + WIDTH / 2) * 4;
    return (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2];
}

// A growing geometry buffer moves on the card instead of being sent again: what was in it has to
// be there afterwards, also when it grows twice before a frame.
void growing_keeps_the_geometry(dai_renderer *r) {
    dai_vertex corners[3] = {};
    corners[0].position = { -2, -2, 0 };
    corners[1].position = { 2, -2, 0 };
    corners[2].position = { 0, 2, 0 };
    for (dai_vertex &v : corners) v.normal = { 0, 0, 1 };
    const uint32_t indices[3] = { 0, 1, 2 };
    const dai_mesh wall = dai_render_mesh_create(r, corners, 3, indices, 3);
    dai_render_camera(r, { 0, 0, 4 }, { 0, 0, 0 }, { 0, 1, 0 }, 60.0f, 0.1f, 100.0f);
    const uint32_t before = middle_pixel(r, wall);
    CHECK(before != middle_pixel(r, wall, 0), "the wall is not in the picture");
    for (uint32_t size = VERTICES; size <= 2 * VERTICES; size += VERTICES) {
        std::vector<dai_vertex> filler(size);
        CHECK(dai_render_mesh_create(r, filler.data(), size, indices, 3) != DAI_MESH_BOX, "%s", dai_render_last_error(r));
    }
    const size_t waiting = dai_render_uploads_pending(r);
    const size_t only_new = (3u * VERTICES + 100) * sizeof(dai_vertex) + (1u << 20);    // the fillers, nothing older
    CHECK(waiting < only_new, "%zu bytes: old geometry is sent again", waiting);
    const uint32_t after = middle_pixel(r, wall);
    CHECK(before == after, "pixel %06x became %06x", before, after);
}

}  // namespace

int main() {
    char err[256] = { 0 };
    const dai_render_desc desc{ WIDTH, HEIGHT, 0, 512, 0, 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 1; }
    loading_pictures_take_portions(r);
    steps_drain_without_a_picture(r);
    growing_keeps_the_geometry(r);
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
