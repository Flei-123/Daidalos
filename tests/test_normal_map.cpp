// Daidalos - which way a normal map leans.
//
//   DAI_SHADER_DIR=shaders ./build/test_normal_map
//
// Maps are +Y up (glTF): red leans along +u, green against +v. A constant map
// leaning towards the light has to make the surface brighter, one leaning away
// has to make it darker.
//
//   [1] UV mapped quads, plain and with a mirrored UV set
//   [2] world projected (triplanar) walls: front, side and top face
//   [3] a wall seen in the mirrored water pass

#include "daidalos.h"
#include "dai_render.h"

#include <cstdio>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

static const uint32_t kW = 96, kH = 96;
static const int kMinDifference = 8;   // of 255, far above rounding

struct NormalTextures { dai_texture flat, red, green; };

// Where the surface stands and which pixel shows it.
struct Probe {
    dai_vec3 position = { 0, 0, 0 };
    float    scale = 2;
    uint32_t x = kW / 2, y = kH / 2;
};

struct Surface {
    dai_mesh          mesh;
    dai_material_desc material;
    Probe             probe;
};

static dai_texture constant_texture(dai_renderer *r, uint8_t x, uint8_t y, uint8_t z) {
    const uint8_t px[4] = { x, y, z, 255 };
    return dai_render_texture_create(r, px, 1, 1, 0);
}

static int brightness(dai_renderer *r, const Surface &s, dai_texture normal_map, dai_vec3 light) {
    dai_material_desc md = s.material;
    md.normal_tex = normal_map;
    dai_render_instance in = dai_render_instance_default();
    in.mesh = s.mesh;
    in.material = dai_render_material_create(r, &md);
    in.position = s.probe.position;
    in.scale = { s.probe.scale, s.probe.scale, s.probe.scale };
    dai_render_light(r, light);
    dai_render_frame(r, &in, 1);
    std::vector<uint8_t> px((size_t)kW * kH * 4);
    dai_render_readback(r, px.data(), px.size());
    return px[((size_t)s.probe.y * kW + s.probe.x) * 4];
}

static void check_leans(dai_renderer *r, const char *what, const Surface &s, const NormalTextures &maps,
                        dai_texture leaning, dai_vec3 toward, dai_vec3 away) {
    const int lit = brightness(r, s, leaning, toward), flat_toward = brightness(r, s, maps.flat, toward);
    const int unlit = brightness(r, s, leaning, away), flat_away = brightness(r, s, maps.flat, away);
    std::printf("  %-22s toward %3d (flat %3d)  away %3d (flat %3d)\n", what, lit, flat_toward, unlit, flat_away);
    CHECK(lit >= flat_toward + kMinDifference, "%s: leaning towards the light is not brighter", what);
    CHECK(unlit <= flat_away - kMinDifference, "%s: leaning away from the light is not darker", what);
}

// A quad facing +z whose u runs along `u_sign` * x and whose v runs down.
static dai_mesh quad(dai_renderer *r, float u_sign) {
    dai_vertex v[4] = {};
    const float xs[4] = { -1, 1, 1, -1 }, ys[4] = { -1, -1, 1, 1 };
    for (int i = 0; i < 4; ++i) {
        v[i].position = { xs[i], ys[i], 0 };
        v[i].normal = { 0, 0, 1 };
        v[i].u = 0.5f + 0.5f * u_sign * xs[i];
        v[i].v = 0.5f - 0.5f * ys[i];
    }
    const uint32_t indices[6] = { 0, 1, 2, 0, 2, 3 };
    return dai_render_mesh_create(r, v, 4, indices, 6);
}

static const dai_vec3 kLeft = { -0.6f, 0, 0.8f }, kRight = { 0.6f, 0, 0.8f };
static const dai_vec3 kBelow = { 0, -0.6f, 0.8f }, kAbove = { 0, 0.6f, 0.8f };

static void check_uv_mapped(dai_renderer *r, const NormalTextures &maps) {
    const Surface plain = { quad(r, 1), dai_material_desc_default(), {} };
    const Surface mirrored = { quad(r, -1), dai_material_desc_default(), {} };
    CHECK(plain.mesh && mirrored.mesh, "quad upload failed: %s", dai_render_last_error(r));
    check_leans(r, "uv red", plain, maps, maps.red, kRight, kLeft);
    check_leans(r, "uv green", plain, maps, maps.green, kAbove, kBelow);
    check_leans(r, "mirrored uv red", mirrored, maps, maps.red, kLeft, kRight);
    check_leans(r, "mirrored uv green", mirrored, maps, maps.green, kAbove, kBelow);
}

static void check_projected(dai_renderer *r, const NormalTextures &maps) {
    Surface box = { DAI_MESH_BOX, dai_material_desc_default(), {} };
    box.material.flags = DAI_MAT_TRIPLANAR;
    // front face: u = +x, v = -y as for a picture on the wall, so green leans up
    check_leans(r, "projected front red", box, maps, maps.red, kRight, kLeft);
    check_leans(r, "projected front green", box, maps, maps.green, kAbove, kBelow);
    // right face: u = -z, v = -y
    dai_render_camera(r, { 10, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, 30.0f, 0.1f, 100.0f);
    check_leans(r, "projected side red", box, maps, maps.red, { 0.8f, 0, -0.6f }, { 0.8f, 0, 0.6f });
    check_leans(r, "projected side green", box, maps, maps.green, { 0.8f, 0.6f, 0 }, { 0.8f, -0.6f, 0 });
    // top face: u = +x, v = +z, so green leans to -z
    dai_render_camera(r, { 0, 10, 0 }, { 0, 0, 0 }, { 0, 0, -1 }, 30.0f, 0.1f, 100.0f);
    check_leans(r, "projected top red", box, maps, maps.red, { 0.6f, 0.8f, 0 }, { -0.6f, 0.8f, 0 });
    check_leans(r, "projected top green", box, maps, maps.green, { 0, 0.8f, -0.6f }, { 0, 0.8f, 0.6f });
}

static void check_water_mirror(dai_renderer *r, const NormalTextures &maps) {
    dai_water_desc lake = {};
    lake.min_x = lake.min_z = -30; lake.max_x = lake.max_z = 30;
    lake.deep_at = 4.0f;
    dai_render_water(r, &lake);
    dai_render_quality(r, DAI_QUALITY_HIGH);
    dai_render_exposure(r, 1.0f);   // the lake returns only part of the light
    dai_render_camera(r, { 0, 0.6f, 10 }, { 0, 0.6f, 0 }, { 0, 1, 0 }, 30.0f, 0.1f, 100.0f);
    // the pixel sees the mirror image of the height 1, well inside the quad
    const Surface wall = { quad(r, 1), dai_material_desc_default(), { { 0, 1.2f, 0 }, 1, kW / 2, 76 } };
    check_leans(r, "water mirror red", wall, maps, maps.red, kRight, kLeft);
    check_leans(r, "water mirror green", wall, maps, maps.green, kAbove, kBelow);
    dai_render_water(r, nullptr);
}

int main() {
    char err[256] = {0};
    dai_render_desc desc = {};
    desc.width = kW; desc.height = kH; desc.msaa = 1; desc.shadow_size = -1;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED: no Vulkan device (%s)\n0 passed, 0 failed\n", err);
        return 0;
    }
    dai_render_sky(r, 0);
    dai_render_fog(r, 0.0f, { 0, 0, 0 });
    dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0.0f);
    dai_render_exposure(r, 0.3f);   // keeps the brightest case below white
    dai_render_camera(r, { 0, 0, 10 }, { 0, 0, 0 }, { 0, 1, 0 }, 30.0f, 0.1f, 100.0f);
    // (0,0,1), (0.6,0,0.8) and (0,0.6,0.8)
    const NormalTextures maps = { constant_texture(r, 128, 128, 255), constant_texture(r, 204, 128, 230),
                                  constant_texture(r, 128, 204, 230) };
    check_uv_mapped(r, maps);
    check_projected(r, maps);
    check_water_mirror(r, maps);
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
