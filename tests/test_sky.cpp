// Daidalos - photographed skies (include/dai_sky.h, src/light/photo_sky.hpp).
//
//   DAI_SHADER_DIR=shaders ./build/test_sky
//
//   [1] a picture says how bright its sky is and where its sun stands, and the
//       copy for the baker has the same sides but no sun
//   [2] the renderer shows it the same way round, turned like the rest
//   [3] a mirror shows the sky, but not its sun
//   [4] without the picture the painted sky is back, to the byte

#include "dai_reflection_probes.h"
#include "dai_sky.h"
#include "light/photo_sky.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDE = 64, HIGH = 32, FRAME = 64;
const uint32_t SUN_X = 48, SUN_Y = 8;           // to the right (+X), halfway up
typedef std::vector<uint8_t> Bytes;

// Shared exponent pixels: grey ahead, red to the right, green behind, blue to
// the left, and a small sun.
Bytes make_file() {
    const char *const header = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 32 +X 64\n";
    Bytes file(header, header + std::strlen(header));
    const uint8_t sides[4][4] = { { 100, 100, 100, 128 }, { 128, 0, 0, 128 }, { 0, 128, 0, 128 }, { 0, 0, 128, 128 } };
    const uint8_t sun[4] = { 255, 255, 255, 142 };
    for (uint32_t y = 0; y < HIGH; ++y)
        for (uint32_t x = 0; x < WIDE; ++x) {
            const uint32_t side = ((x + WIDE / 2 + WIDE / 8) / (WIDE / 4)) % 4;
            const uint8_t *px = x == SUN_X && y == SUN_Y ? sun : sides[side];
            file.insert(file.end(), px, px + 4);
        }
    return file;
}

struct Rgb { float c[3]; };

bool only(const Rgb &p, int channel) {
    for (int i = 0; i < 3; ++i)
        if (i != channel && p.c[i] > p.c[channel] * 0.3f) return false;
    return p.c[channel] > 0;
}

void test_reading(const Bytes &file, dailight::PhotoSky *sky) {
    std::printf("[1] reading\n");
    std::string error;
    CHECK(dailight::read_photo_sky(file.data(), file.size(), sky, &error), "read: %s", error.c_str());
    const dai_vec3 &s = sky->light.sun_direction;
    CHECK(sky->light.has_sun && s.x > 0.6f && s.y > 0.6f && std::fabs(s.z) < 0.1f, "sun at %.2f %.2f %.2f", s.x, s.y, s.z);
    CHECK(sky->brightest > 0.5f && sky->brightest < 20, "the sky ends at %.2f", sky->brightest);
    auto seen = [&](dai_vec3 dir) { Rgb p; sky->dome.radiance(dir, p.c); return p; };
    CHECK(only(seen({ 1, -0.2f, 0 }), 0) && only(seen({ 0, 0.2f, 1 }), 1) && only(seen({ -1, 0.2f, 0 }), 2), "sides");
    CHECK(seen(s).c[1] <= sky->brightest, "the sun is in the baker's copy: %.1f", seen(s).c[1]);
    sky->dome.turn = 90;        // what stood at +X now stands at -Z
    CHECK(only(seen({ 0, -0.2f, -1 }), 0), "turned");
    const dai_vec3 turned = dailight::turned_sky({ 1, 0, 0 }, 90);
    CHECK(turned.z < -0.99f, "a turned direction: %.2f %.2f %.2f", turned.x, turned.y, turned.z);
    CHECK(!dailight::read_photo_sky(file.data(), file.size() / 2, sky, &error), "half a file is taken for a whole one");
    dailight::read_photo_sky(file.data(), file.size(), sky, &error);
}

dai_renderer *open_renderer() {
    dai_render_desc desc = {};
    desc.width = desc.height = FRAME;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return nullptr; }
    dai_render_quality(r, DAI_QUALITY_LOW);
    dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0);
    dai_render_exposure(r, 1);
    return r;
}

Bytes draw(dai_renderer *r, dai_vec3 look, const dai_render_instance *inst, uint32_t count) {
    dai_render_camera(r, { 0, 0, 0 }, look, { 0, 1, 0 }, 20, 0.05f, 50);
    CHECK(dai_render_frame(r, inst, count) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Bytes p((size_t)FRAME * FRAME * 4);
    dai_render_readback(r, p.data(), p.size());
    return p;
}

Rgb middle(const Bytes &p) {
    const uint8_t *px = &p[((size_t)FRAME / 2 * FRAME + FRAME / 2) * 4];
    return Rgb{ { (float)px[0], (float)px[1], (float)px[2] } };
}

void test_drawing(dai_renderer *r, const dailight::PhotoSky &sky) {
    std::printf("[2] drawing\n");
    auto seen = [&](dai_vec3 look) { return middle(draw(r, look, nullptr, 0)); };
    dai_render_sky_look(r, 1, 0, sky.brightest);
    CHECK(only(seen({ 1, -0.2f, 0 }), 0) && only(seen({ 0, 0.2f, 1 }), 1) && only(seen({ -1, 0.2f, 0 }), 2), "sides");
    CHECK(seen(sky.light.sun_direction).c[1] > 250, "the sun is not where it was measured");
    dai_render_sky_look(r, 1, 90, sky.brightest);
    CHECK(only(seen({ 0, -0.2f, -1 }), 0), "turned");
    CHECK(seen(dailight::turned_sky(sky.light.sun_direction, 90)).c[1] > 250, "the sun did not turn along");
    const float full = seen({ 0, -0.2f, -1 }).c[0];
    dai_render_sky_look(r, 0.3f, 90, sky.brightest);
    CHECK(seen({ 0, -0.2f, -1 }).c[0] < full - 40, "brightness");
}

void test_mirror(dai_renderer *r, const dailight::PhotoSky &sky) {
    std::printf("[3] in a mirror\n");
    dai_render_sky_look(r, 1, 0, sky.brightest);
    const dai_reflection_probe open_air{ { 0, 0, 0 }, { 0, 0, 0, 1 }, { 100, 100, 100 } };
    CHECK(dai_render_reflection_probes(r, &open_air, 1, nullptr, 0) == DAI_OK, "probe: %s", dai_render_last_error(r));
    dai_material_desc d = dai_material_desc_default();
    d.metallic = 1;
    d.roughness = 0.03f;
    dai_render_instance mirror = dai_render_instance_default();
    mirror.mesh = DAI_MESH_SPHERE;
    mirror.material = dai_render_material_create(r, &d);
    mirror.color = { 1, 1, 1 };
    mirror.scale = { 0.5f, 0.5f, 0.5f };
    // halfway between the way to the camera and the side is what shows the side
    auto reflected = [&](dai_vec3 at) { mirror.position = at; return middle(draw(r, at, &mirror, 1)); };
    CHECK(only(reflected({ 0, 0, -2 }), 1), "straight on it shows what is behind the camera");
    dai_render_exposure(r, 0.1f);       // the capped spot is no longer white, the sun would be
    const dai_vec3 s = sky.light.sun_direction;
    const Rgb glare = reflected({ -s.x * 2, -s.y * 2, -s.z * 2 });
    CHECK(glare.c[1] < 200 && glare.c[0] > 60, "the sun in the mirror: %.0f %.0f %.0f", glare.c[0], glare.c[1], glare.c[2]);
    dai_render_exposure(r, 1);
}

}  // namespace

int main() {
    const Bytes file = make_file();
    dailight::PhotoSky sky;
    test_reading(file, &sky);
    dai_renderer *r = open_renderer();
    if (!r) return 1;
    const Bytes painted = draw(r, { 0, 0.3f, -1 }, nullptr, 0);
    CHECK(dai_render_sky_picture(r, sky.texels.data(), sky.w, sky.h) == DAI_OK, "upload: %s", dai_render_last_error(r));
    test_drawing(r, sky);
    test_mirror(r, sky);
    std::printf("[4] without\n");
    CHECK(dai_render_sky_picture(r, nullptr, 0, 0) == DAI_OK, "could not be removed");
    CHECK(draw(r, { 0, 0.3f, -1 }, nullptr, 0) == painted, "the painted sky did not come back");
    dai_render_destroy(r);
    std::printf("sky: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
