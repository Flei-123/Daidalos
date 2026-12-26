// The maps of the sun are kept while no caster moved far enough to show in their
// texels, and drawn again once small moves have added up.
//
//   DAI_SHADER_DIR=shaders ./build/test_shadow_kept

#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 160, HEIGHT = 120;
const float TINY = 0.0002f;     // metres; a texel of the nearest map covers several millimetres

struct Scene {
    dai_renderer *r;
    std::vector<dai_render_instance> parts;

    explicit Scene(dai_renderer *renderer) : r(renderer), parts(2, dai_render_instance_default()) {
        parts[0].scale = dai_vec3{ 8, 0.1f, 8 };
        parts[1].position = dai_vec3{ 0, 1, 0 };
        parts[1].scale = dai_vec3{ 0.3f, 0.3f, 0.3f };
        frame();
    }
    // The triangles that went into shadow maps: none when every map was kept.
    uint32_t frame() {
        dai_render_frame(r, parts.data(), (uint32_t)parts.size());
        return dai_render_last_shadow_triangles(r);
    }
    std::vector<uint8_t> picture() {
        std::vector<uint8_t> px((size_t)WIDTH * HEIGHT * 4);
        dai_render_readback(r, px.data(), px.size());
        return px;
    }
};

void test_what_does_not_show(Scene &s) {
    CHECK(s.frame() == 0, "maps drawn again although nothing changed");
    s.parts[1].color = dai_vec3{ 1, 0, 0 };
    s.parts[1].emissive = 0.7f;
    CHECK(s.frame() == 0, "maps drawn again for a color");
    s.parts[1].position.x += TINY;
    CHECK(s.frame() == 0, "maps drawn again for a fifth of a millimetre");
}

void test_small_moves_add_up(Scene &s) {
    int again = 0;
    for (int i = 0; i < 100; ++i) {
        s.parts[1].position.x += TINY;
        again += s.frame() > 0;
    }
    std::printf("  2 cm in 100 steps: maps drawn in %d frames\n", again);
    CHECK(again >= 2 && again <= 50, "%d of 100 frames drew the maps", again);
}

void test_what_shows(Scene &s) {
    s.parts[1].position.x += 0.5f;
    CHECK(s.frame() > 0, "a caster moved half a metre and its shadow stayed");
    s.parts[1].rotation = dai_quat{ 0, std::sin(0.4f), 0, std::cos(0.4f) };
    CHECK(s.frame() > 0, "a caster turned and its shadow did not");
    s.parts[1].scale.y = 0.6f;
    CHECK(s.frame() > 0, "a caster grew and its shadow did not");
    s.parts[1].mesh = DAI_MESH_SPHERE;
    CHECK(s.frame() > 0, "another mesh with the old shadow");
    const std::vector<uint8_t> with = s.picture();
    s.parts.pop_back();
    CHECK(s.frame() > 0, "a caster went and its shadow stayed");
    CHECK(s.picture() != with, "the caster never showed");
}

// The opposite quaternion is the same turn.
void test_the_same_turn(Scene &s) {
    dai_quat &q = s.parts[1].rotation;
    q = dai_quat{ -q.x, -q.y, -q.z, -q.w };
    CHECK(s.frame() == 0, "maps drawn again for the same turn");
}

}  // namespace

int main() {
    dai_render_desc desc{};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 77; }
    dai_render_camera(r, dai_vec3{ 0, 3, 6 }, dai_vec3{ 0, 0, 0 }, dai_vec3{ 0, 1, 0 }, 50, 0.1f, 40);
    dai_render_light(r, dai_vec3{ 0.4f, 0.8f, 0.3f });
    Scene scene(r);
    test_what_does_not_show(scene);
    test_small_moves_add_up(scene);
    test_the_same_turn(scene);
    test_what_shows(scene);
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
