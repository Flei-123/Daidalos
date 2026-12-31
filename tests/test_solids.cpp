// dai_solids_near and dai_terrain_height against what the physics itself says.
#include "daidalos.h"
#include "dai_query.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(cond, what) do { \
    if (cond) ++g_pass; \
    else { ++g_fail; std::printf("  FAIL %s\n", what); } \
} while (0)

namespace {

dai_world *make_world() {
    dai_config cfg{};
    cfg.tick_hz = 60; cfg.max_bodies = 64; cfg.physics_threads = 1;
    dai_world *w = nullptr;
    dai_create(&cfg, &w);
    return w;
}

void bodies() {
    dai_world *w = make_world();
    dai_body_desc d{};
    d.shape = DAI_SHAPE_BOX; d.motion = DAI_STATIC; d.half_extent = { 1, 1, 1 }; d.rotation = { 0, 0, 0, 1 };
    const dai_body near = dai_body_create(w, &d);
    d.position = { 30, 0, 0 };
    dai_body_create(w, &d);
    dai_compound_part parts[2]{};
    for (int i = 0; i < 2; ++i) {
        parts[i].shape = DAI_SHAPE_SPHERE; parts[i].half_extent = { 0.5f, 0, 0 };
        parts[i].offset = { 0, i * 4.0f, 0 }; parts[i].rotation = { 0, 0, 0, 1 };
    }
    d.shape = DAI_SHAPE_COMPOUND; d.position = { 0, 0, 5 }; d.parts = parts; d.part_count = 2;
    dai_body_create(w, &d);

    std::vector<dai_solid> out(8);
    uint32_t n = dai_solids_near(w, { 0, 0, 0 }, 8, nullptr, out.data(), 8);
    CHECK(n == 3, "the near box and both parts of the compound");
    CHECK(n == 3 && std::fabs(out[1].position.y) < 1e-3f && std::fabs(out[2].position.y - 4) < 1e-3f &&
          std::fabs(out[2].position.z - 5) < 1e-3f, "compound parts where they were placed");
    const dai_ray_filter filter{ &near, 1, 1, 0 };
    CHECK(dai_solids_near(w, { 0, 0, 0 }, 8, &filter, out.data(), 8) == 2, "an ignored body is left out");
    CHECK(dai_solids_near(w, { 0, 0, 0 }, 8, nullptr, out.data(), 1) == 1, "never more than asked for");
    dai_destroy(w);
}

void terrain() {
    dai_world *w = make_world();
    float height = 0;
    CHECK(!dai_terrain_height(w, 0, 0, &height), "no terrain, no height");
    const uint32_t samples = 32;
    std::vector<float> heights;
    for (uint32_t row = 0; row < samples; ++row)
        for (uint32_t col = 0; col < samples; ++col)
            heights.push_back(0.8f * std::sin(0.7f * col) * std::cos(0.9f * row));
    dai_terrain_shape t{};
    t.heights = heights.data(); t.samples = samples; t.spacing = 0.5f; t.origin = { -4, 1, -4 };
    if (dai_world_set_terrain(w, &t) != DAI_OK) { std::printf("  (no terrain collision here)\n"); dai_destroy(w); return; }
    dai_step(w);
    float worst = 0;
    for (int i = 0; i < 200; ++i) {
        const float x = -3.9f + 0.0731f * i, z = -3.7f + 0.0513f * ((i * 37) % 200);
        dai_ray_hit hit{};
        if (!dai_raycast(w, { x, 20, z }, { 0, -1, 0 }, 40, &hit) || !dai_terrain_height(w, x, z, &height)) continue;
        worst = std::fmax(worst, std::fabs(hit.point.y - height));
    }
    std::printf("  terrain height against rays: %.1f mm\n", worst * 1000);
    CHECK(worst < 0.02f, "terrain height agrees with the collision shape");
    CHECK(!dai_terrain_height(w, 100, 0, &height), "outside the terrain");
    dai_destroy(w);
}

}  // namespace

int main() {
    bodies();
    terrain();
    std::printf("test_solids: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
