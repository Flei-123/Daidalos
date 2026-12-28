// Daidalos - waves in the picture against waves in the simulation (dai_sea.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_sea_picture [folder for pictures]
//
//   [1] the drawn surface lies where surface_at() says, measured with plates that are
//       sunk into the water step by step until they vanish
//   [2] a level lake looks the same before and after there were waves
//   [3] the same moment gives the same picture, another one another
//   [4] a storm foams, a breeze hardly does

#include "dai_render.h"
#include "dai_sea.h"
#include "sea/picture.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const int WIDTH = 320, HEIGHT = 180;
typedef std::vector<uint8_t> Picture;       // RGBA
typedef std::vector<dai_render_instance> Scene;

struct Sea {
    daisea::Field field;
    daisea::Picture picture;
};

daisea::SeaState wind(float height, float length) {
    daisea::SeaState s;
    s.height = height; s.length = length;
    s.toward_x = 0.5f; s.toward_z = -0.86f;
    return s;
}

void show_sea(dai_renderer *r, Sea *sea, double seconds, float foam) {
    sea->picture.draw(&sea->field, seconds, seconds, 0);
    dai_sea_desc d = {};
    d.side = daisea::SIDE;
    for (int t = 0; t < daisea::TILES; ++t) { d.metres[t] = daisea::TILE[t].metres; d.turn[t] = daisea::TILE[t].turn; }
    d.moved = sea->picture.moved();
    d.slopes = sea->picture.slopes();
    d.height = sea->field.state().height;
    d.foam = foam;
    dai_render_sea(r, &d);
}

void show_water(dai_renderer *r, float time) {
    dai_water_desc w = {};
    w.min_x = w.min_z = -8000; w.max_x = w.max_z = 8000;
    w.shallow_color = { 0.03f, 0.10f, 0.10f };
    w.deep_color = { 0.004f, 0.014f, 0.02f };
    w.ripple_strength = 0.045f;
    w.flow = { 0.5f, -0.86f };
    w.time = time;
    dai_render_water(r, &w);
}

Picture draw(dai_renderer *r, const Scene &scene = {}) {
    CHECK(dai_render_frame(r, scene.data(), (uint32_t)scene.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    Picture px((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, px.data(), px.size());
    return px;
}

void save(const char *folder, const char *name, const Picture &px) {
    if (!folder) return;
    const std::string path = std::string(folder) + "/" + name + ".ppm";
    FILE *f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6 %d %d 255\n", WIDTH, HEIGHT);
    for (size_t i = 0; i < px.size(); i += 4) std::fwrite(&px[i], 1, 3, f);
    std::fclose(f);
}

struct Deviation { float mean, worst, share_over_10cm; };

// Looks straight down in parallel lines from `eye_height` on plates that hang at the
// height the simulation gives, plus an offset. Halving the offset finds the surface.
Deviation measure(dai_renderer *r, Sea *sea, double seconds, float eye_height) {
    const float HALF_VIEW = 16, SPACING = 2.6f, REACH = 1.5f;
    const float per_metre = (float)HEIGHT / (2 * HALF_VIEW);
    dai_render_camera(r, { 0, eye_height, 0 }, { 0, 0, 0 }, { 0, 0, -1 }, 60, 0.1f, 200);
    dai_render_ortho(r, HALF_VIEW);
    dai_material_desc glowing = dai_material_desc_default();
    glowing.base_color = { 0, 0, 0 };
    glowing.emissive = { 40, 0, 0 };
    static dai_material red = dai_render_material_create(r, &glowing);
    struct Plate { dai_vec3 at; float low, high; };
    std::vector<Plate> plates;
    const daisea::Moment &moment = sea->field.at(seconds);
    for (float x = -24; x <= 24; x += SPACING)
        for (float z = -13; z <= 13; z += SPACING)
            plates.push_back({ { x, daisea::surface_at(moment, x, z).y, z }, -REACH, REACH });
    for (int step = 0; step < 10; ++step) {
        Scene scene;
        for (const Plate &p : plates) {
            dai_render_instance b = dai_render_instance_default();
            b.mesh = DAI_MESH_BOX;
            b.scale = { 0.22f, 0.0005f, 0.22f };
            b.position = { p.at.x, p.at.y + 0.5f * (p.low + p.high), p.at.z };
            b.material = red;
            scene.push_back(b);
        }
        const Picture px = draw(r, scene);
        for (Plate &p : plates) {
            const int x = (int)(WIDTH * 0.5f + p.at.x * per_metre), y = (int)(HEIGHT * 0.5f + p.at.z * per_metre);
            const uint8_t *c = &px[((size_t)y * WIDTH + x) * 4];
            const bool seen = c[0] > 180 && c[2] < 120;
            (seen ? p.high : p.low) = 0.5f * (p.low + p.high);
        }
    }
    Deviation d{ 0, 0, 0 };
    for (const Plate &p : plates) {
        const float off = std::fabs(0.5f * (p.low + p.high));
        d.mean += off / (float)plates.size();
        d.worst = std::max(d.worst, off);
        if (off > 0.1f) d.share_over_10cm += 1.0f / (float)plates.size();
    }
    dai_render_ortho(r, 0);
    return d;
}

void check_deviation(dai_renderer *r, Sea *sea) {
    show_water(r, 0);
    const struct { float height, length; } seas[] = { { 0.5f, 25 }, { 3, 90 }, { 9, 170 } };
    for (const auto &s : seas) {
        sea->field.set(wind(s.height, s.length));
        show_sea(r, sea, 21.35, 0);
        const Deviation d = measure(r, sea, 21.35, 19);
        std::printf("  waves of %.1f m: picture and simulation differ by %.1f cm on average, %.1f cm at worst\n",
                    s.height, d.mean * 100, d.worst * 100);
        CHECK(d.mean < 0.01f + 0.01f * s.height, "%.3f m on average", d.mean);
        CHECK(d.share_over_10cm < 0.12f, "%.0f %% are off by more than 10 cm", d.share_over_10cm * 100);
    }
}

void look_out(dai_renderer *r) {
    dai_render_camera(r, { 0, 14, 0 }, { 60, 6, -100 }, { 0, 1, 0 }, 60, 0.3f, 9000);
}

long changed(const Picture &a, const Picture &b, int by) {
    long n = 0;
    for (size_t i = 0; i < a.size(); ++i) n += std::abs((int)a[i] - (int)b[i]) > by;
    return n;
}

double brightness(const Picture &px) {
    double sum = 0;
    for (size_t i = (size_t)WIDTH * (HEIGHT / 2) * 4; i < px.size(); i += 4) sum += px[i] + px[i + 1] + px[i + 2];
    return sum / (3.0 * WIDTH * (HEIGHT / 2));
}

void check_lake_stays(dai_renderer *r, Sea *sea) {
    look_out(r);
    dai_render_sea(r, nullptr);
    show_water(r, 5);
    const Picture before = draw(r);
    show_sea(r, sea, 5, 1);
    CHECK(draw(r) != before, "waves changed nothing");
    dai_render_sea(r, nullptr);
    CHECK(draw(r) == before, "a lake looks different after a storm");
}

void check_moments(dai_renderer *r, Sea *sea, const char *folder) {
    look_out(r);
    dai_render_quality(r, DAI_QUALITY_HIGH);
    show_water(r, 5);
    sea->field.set(wind(9, 170));
    show_sea(r, sea, 5, 0);
    const Picture bare = draw(r);
    show_sea(r, sea, 5, 1);
    const Picture storm = draw(r);
    show_sea(r, sea, 9, 1);
    CHECK(changed(draw(r), storm, 6) > WIDTH * HEIGHT / 8, "the sea stands still");
    show_sea(r, sea, 5, 1);
    CHECK(changed(draw(r), storm, 2) == 0, "the same moment gives another picture");
    save(folder, "storm", storm);
    CHECK(brightness(storm) > brightness(bare) * 1.03, "no foam: %.1f with, %.1f without", brightness(storm), brightness(bare));
    sea->field.set(wind(0.5f, 25));
    show_sea(r, sea, 5, 0);
    save(folder, "breeze", draw(r));
    dai_render_quality(r, DAI_QUALITY_MEDIUM);
}

}  // namespace

int main(int argc, char **argv) {
    char err[256] = { 0 };
    dai_render_desc desc = {};
    desc.width = WIDTH; desc.height = HEIGHT;
    desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) {
        std::printf("SKIPPED: no Vulkan device (%s)\n0 passed, 0 failed\n", err);
        return 0;
    }
    dai_render_fog(r, 0, { 0.45f, 0.52f, 0.6f });
    dai_render_sun(r, { 0.5f, 0.35f, -0.6f }, { 1, 0.95f, 0.9f }, 1.5f);
    std::unique_ptr<Sea> sea(new Sea());
    check_deviation(r, sea.get());
    check_lake_stays(r, sea.get());
    check_moments(r, sea.get(), argc > 1 ? argv[1] : nullptr);
    dai_render_destroy(r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
