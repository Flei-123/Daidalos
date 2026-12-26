// Meshes reach graphics memory through copies the next frame records: every
// picture shows what its mesh held last, also while the frame before is drawn.
//
//   DAI_SHADER_DIR=shaders ./build/test_mesh_upload

#include "dai_render.h"

#include <cstdio>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 128, HEIGHT = 128;

// An upright sheet of `size` metres that faces the camera, `rows` strips high.
dai_mesh sheet(dai_renderer *r, float size, uint32_t rows) {
    std::vector<dai_vertex> verts;
    std::vector<uint32_t> indices;
    for (uint32_t row = 0; row <= rows; ++row)
        for (float side : { -0.5f, 0.5f }) {
            dai_vertex v{};
            v.position = dai_vec3{ side * size, ((float)row / (float)rows - 0.5f) * size, 0 };
            v.normal = dai_vec3{ 0, 0, 1 };
            verts.push_back(v);
        }
    for (uint32_t row = 0; row < rows; ++row)
        for (uint32_t corner : { 0u, 1u, 2u, 1u, 3u, 2u }) indices.push_back(row * 2 + corner);
    return dai_render_mesh_create(r, verts.data(), (uint32_t)verts.size(), indices.data(), (uint32_t)indices.size());
}

std::vector<uint8_t> photograph(dai_renderer *r, dai_mesh mesh) {
    dai_render_instance in = dai_render_instance_default();
    in.mesh = mesh;
    in.scale = dai_vec3{ 1, 1, 1 };
    dai_render_frame(r, &in, 1);
    std::vector<uint8_t> px((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

void test_growing_keeps_what_is_there(dai_renderer *r) {
    const dai_mesh first = sheet(r, 1.0f, 1);
    const std::vector<uint8_t> before = photograph(r, first);
    CHECK(before != photograph(r, sheet(r, 0.3f, 1)), "the size of a sheet does not show");
    dai_mesh last = first;
    for (int i = 0; i < 40; ++i) last = sheet(r, 1.0f, 500);
    CHECK(photograph(r, first) == before, "the first mesh changed when the buffers grew");
    CHECK(photograph(r, last) == before, "the last of many meshes is wrong");
}

void test_the_last_content_of_a_range_counts(dai_renderer *r) {
    const std::vector<uint8_t> small = photograph(r, sheet(r, 0.4f, 7));
    const dai_mesh first = sheet(r, 0.8f, 7);
    dai_render_mesh_destroy(r, first);
    const dai_mesh second = sheet(r, 0.4f, 7);
    CHECK(second == first, "the freed range was not used again");
    CHECK(photograph(r, second) == small, "a range filled twice before one frame shows the wrong mesh");
}

// No readback in between: the frame before is still being drawn.
void test_a_new_mesh_every_frame(dai_renderer *r) {
    const std::vector<uint8_t> small = photograph(r, sheet(r, 0.5f, 9));
    dai_mesh mesh = sheet(r, 1.0f, 9);
    for (int frame = 0; frame < 20; ++frame) {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = mesh;
        in.scale = dai_vec3{ 1, 1, 1 };
        dai_render_frame(r, &in, 1);
        dai_render_mesh_destroy(r, mesh);
        mesh = sheet(r, frame % 2 ? 1.0f : 0.5f, 9);
    }
    dai_render_mesh_destroy(r, mesh);
    CHECK(photograph(r, sheet(r, 0.5f, 9)) == small, "a mesh made every frame ends up wrong");
}

}  // namespace

int main() {
    dai_render_desc desc{};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 77; }
    dai_render_camera(r, dai_vec3{ 0, 0, 2 }, dai_vec3{ 0, 0, 0 }, dai_vec3{ 0, 1, 0 }, 45, 0.1f, 50);
    dai_render_light(r, dai_vec3{ 0.4f, 0.7f, 0.6f });
    test_growing_keeps_what_is_there(r);
    test_the_last_content_of_a_range_counts(r);
    test_a_new_mesh_every_frame(r);
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
