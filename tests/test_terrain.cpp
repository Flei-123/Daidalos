// Daidalos - heightmap terrain: no cracks between levels of detail, and the
// collision surface is the drawn one.
//
//   DAI_SHADER_DIR=shaders ./build/test_terrain
//
//   [1] a bare terrain seen from above never lets the clear colour through,
//       although several levels of detail meet on screen
//   [2] distance actually lowers the triangle count
//   [3] a ball dropped on the collision shape comes to rest on the heights

#include "daidalos.h"
#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t kSamples = 513, kW = 480, kH = 270;
static const float kSpacing = 1.0f;

// Jagged on purpose: every level of detail cuts a different amount off the
// peaks, which is what opens cracks when levels do not meet.
static std::vector<float> rough_heights() {
    std::vector<float> h((size_t)kSamples * kSamples);
    for (uint32_t z = 0; z < kSamples; ++z)
        for (uint32_t x = 0; x < kSamples; ++x)
            h[(size_t)z * kSamples + x] = 6.0f * std::sin(x * 1.3f) * std::sin(z * 1.1f) +
                                          10.0f * std::sin(x * 0.06f) + 8.0f * std::cos(z * 0.045f);
    return h;
}

static int clear_pixels(dai_renderer *r) {
    std::vector<uint8_t> px((size_t)kW * kH * 4);
    dai_render_readback(r, px.data(), px.size());
    int n = 0;
    for (size_t i = 0; i < px.size(); i += 4)
        if (px[i] > 200 && px[i + 1] < 40 && px[i + 2] > 200) ++n;
    return n;
}

static void check_render(dai_renderer *r, const std::vector<float> &h) {
    dai_terrain_desc d = {};
    d.heights = h.data(); d.samples = kSamples; d.spacing = kSpacing;
    for (auto &l : d.layers) l.color = { 0.3f, 0.3f, 0.3f };
    CHECK(dai_render_terrain(r, &d) == DAI_OK, "terrain: %s", dai_render_last_error(r));

    dai_render_sky(r, 0);
    dai_render_clear_color(r, 1.0f, 0.0f, 1.0f);
    dai_render_fog(r, 0.0f, { 0, 0, 0 });
    const uint32_t full = 2 * (kSamples - 1) * (kSamples - 1);
    int holes = 0;
    uint32_t most_triangles = 0;
    // looking straight down from several places; at height H the view covers
    // about H to each side, so the footprint stays inside the terrain and any
    // clear pixel is a hole in the surface
    const float spots[5][3] = { { 256, 160, 256 }, { 200, 170, 300 }, { 300, 180, 210 },
                                { 180, 90, 180 }, { 262.3f, 220, 249.7f } };
    for (const auto &s : spots) {
        dai_render_camera(r, { s[0], s[1], s[2] }, { s[0] + 0.5f, 0, s[2] - 0.5f }, { 0, 0, -1 },
                          60.0f, 1.0f, 900.0f);
        dai_render_frame(r, nullptr, 0);
        holes += clear_pixels(r);
        uint32_t tris = dai_render_last_triangles(r);
        if (tris > most_triangles) most_triangles = tris;
    }
    CHECK(holes == 0, "%d clear pixels seen through the terrain", holes);
    CHECK(most_triangles > 0 && most_triangles < full / 4, "%u triangles of %u", most_triangles, full);
}

static void check_collision(const std::vector<float> &h) {
    dai_config cfg = {};
    cfg.backend = DAI_PHYSICS_TALOS;
    dai_world *w = nullptr;
    if (dai_create(&cfg, &w) != DAI_OK) {
        std::printf("SKIPPED collision half: built without Talos\n");
        return;
    }
    dai_terrain_shape t = {};
    t.heights = h.data(); t.samples = kSamples; t.spacing = kSpacing;
    CHECK(dai_world_set_terrain(w, &t) == DAI_OK, "no heightfield collision: %s", dai_last_error(w));

    dai_body_desc b = {};
    b.shape = DAI_SHAPE_SPHERE; b.motion = DAI_DYNAMIC;
    b.half_extent = { 3, 3, 3 };
    b.linear_damping = 0.5f; b.angular_damping = 0.9f;
    // the bottom of the broad valley the two long waves form
    b.position = { 78.5f, 25.0f, 69.8f };
    dai_body ball = dai_body_create(w, &b);
    for (int i = 0; i < 900; ++i) dai_step(w);
    dai_transform at = {};
    dai_body_get(w, ball, &at);
    dai_vec3 p = at.position;
    int x = (int)std::lround(p.x), z = (int)std::lround(p.z);
    bool inside = x > 4 && z > 4 && x < (int)kSamples - 4 && z < (int)kSamples - 4;
    CHECK(inside, "ball left the terrain: %.1f %.1f %.1f", p.x, p.y, p.z);
    if (inside) {
        float top = -1e30f;
        for (int dz = -3; dz <= 3; ++dz)
            for (int dx = -3; dx <= 3; ++dx) top = std::fmax(top, h[(size_t)(z + dz) * kSamples + x + dx]);
        float bottom = p.y - 3.0f;
        CHECK(bottom < top + 0.3f && bottom > top - 8.0f, "ball bottom %.2f, ground peak %.2f", bottom, top);
    }
    dai_destroy(w);
}

int main() {
    std::vector<float> h = rough_heights();
    check_collision(h);
    char err[256] = {0};
    dai_render_desc desc = {};
    desc.width = kW; desc.height = kH; desc.msaa = 1; desc.shadow_size = -1;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED render half: no Vulkan device (%s)\n", err);
    } else {
        check_render(r, h);
        dai_render_destroy(r);
    }
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
