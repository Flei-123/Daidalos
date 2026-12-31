// A camera that is not finite never reaches the card: the call says so and the
// view that was set before stays.
//
//   DAI_SHADER_DIR=shaders ./build/test_camera_guard

#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_fail = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_fail; std::printf("  FAIL line %d: %s\n", __LINE__, #cond); } } while (0)

const int WIDTH = 96, HEIGHT = 54;

std::vector<uint8_t> draw(dai_renderer *r) {
    dai_render_instance box = dai_render_instance_default();
    box.mesh = DAI_MESH_BOX;
    box.scale = { 1, 1, 1 };
    std::vector<uint8_t> picture((size_t)WIDTH * HEIGHT * 4);
    CHECK(dai_render_frame(r, &box, 1) == DAI_OK);
    CHECK(dai_render_readback(r, picture.data(), picture.size()) == DAI_OK);
    return picture;
}

void test_refused_views(dai_renderer *r) {
    const dai_vec3 eye{ 3, 2, 5 }, at{ 0, 0, 0 }, up{ 0, 1, 0 };
    const float nan = std::nanf(""), inf = INFINITY;
    CHECK(dai_render_camera(r, eye, at, up, 50, 0.1f, 100) == DAI_OK);
    const std::vector<uint8_t> before = draw(r);

    CHECK(dai_render_camera(r, { nan, 2, 5 }, at, up, 50, 0.1f, 100) == DAI_ERR_INVALID_ARG);
    CHECK(std::strstr(dai_render_last_error(r), "camera rejected") != nullptr);
    CHECK(dai_render_camera(r, eye, { 0, inf, 0 }, up, 50, 0.1f, 100) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera(r, eye, at, { 0, nan, 0 }, 50, 0.1f, 100) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera(r, eye, at, up, nan, 0.1f, 100) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera(r, eye, at, up, 0, 0.1f, 100) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera(r, eye, at, up, 50, 0.1f, inf) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera(r, eye, at, up, 50, 100, 0.1f) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_camera2(r, { inf, 0, 0 }, at, up, 50) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_lens_shift(r, 0, nan) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_ortho(r, inf) == DAI_ERR_INVALID_ARG);
    CHECK(dai_render_ortho2(r, nan) == DAI_ERR_INVALID_ARG);
    CHECK(draw(r) == before);
}

} // namespace

int main() {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return 1; }
    test_refused_views(r);
    dai_render_destroy(r);
    std::printf("%d failed\n", g_fail);
    return g_fail ? 1 : 0;
}
