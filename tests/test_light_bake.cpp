// The light baker against cases with a known answer, and the file it writes.
//
//   ./build/test_light_bake

#include "dai_parallel.hpp"
#include "light/bake/bake.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace dailight;

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

void add_quad(daimodel::TriMesh *m, V3 a, V3 b, V3 c, V3 d) {       /* counter clockwise seen from the front */
    const uint32_t base = (uint32_t)m->pos.size();
    V3 n = cross(sub(b, a), sub(c, a));
    n = mul(n, 1 / length(n));
    for (V3 p : { a, b, c, d }) { m->pos.push_back(p); m->nrm.push_back(n); }
    for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m->idx.push_back(base + i);
}

/* `inward` turns the faces into the box: a room. */
BakeShape box(V3 half, bool inward) {
    daimodel::TriMesh m;
    for (int axis = 0; axis < 3; ++axis)
        for (int side = -1; side <= 1; side += 2) {
            auto corner = [&](double u, double v) {
                double c[3];
                c[axis] = side; c[(axis + 1) % 3] = u * side; c[(axis + 2) % 3] = v;
                return v3(c[0] * half.x, c[1] * half.y, c[2] * half.z);
            };
            if (inward) add_quad(&m, corner(-1, 1), corner(1, 1), corner(1, -1), corner(-1, -1));
            else        add_quad(&m, corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1));
        }
    BakeShape s;
    s.levels.push_back(m);
    return s;
}

uint32_t add_object(BakeScene *scene, const BakeShape &shape, V3 at, float albedo, float emission = 0) {
    BakeObject o;
    o.shape = (uint32_t)scene->shapes.size();
    o.albedo = { albedo, albedo, albedo };
    o.emission = { emission, emission, emission };
    o.identity.node = (uint32_t)scene->objects.size() + 1;
    o.identity.position = { (float)at.x, (float)at.y, (float)at.z };
    o.identity.scale = { 1, 1, 1 };
    scene->shapes.push_back(shape);
    scene->objects.push_back(o);
    return o.shape;
}

BakedLight baked(const BakeScene &scene) {
    BakedLight light;
    BakeReport report;
    std::string error;
    CHECK(bake(scene, &light, &report, &error), "did not bake: %s", error.c_str());
    return light;
}

/* The light at a corner blend of the object's finest level, by its triangle. */
float light_at(const BakedLight &l, uint32_t object, uint32_t triangle, float w0, float w1, int channel = 0) {
    const LitPart &p = l.parts[object];
    const ChartedMesh::Level &m = l.meshes[p.mesh].levels[0];
    const float w[3] = { w0, w1, 1 - w0 - w1 };
    float u = 0, v = 0;
    for (int k = 0; k < 3; ++k) {
        u += m.uv[m.idx[triangle * 3 + k] * 2] * w[k];
        v += m.uv[m.idx[triangle * 3 + k] * 2 + 1] * w[k];
    }
    const uint32_t x = (uint32_t)((p.uv_offset[0] + u * p.uv_scale[0]) * l.page_size);
    const uint32_t y = (uint32_t)((p.uv_offset[1] + v * p.uv_scale[1]) * l.page_size);
    float rgb[3];
    unpack_rgb9e5(l.irradiance[((size_t)p.page * l.page_size + y) * l.page_size + x], rgb);
    return rgb[channel];
}

const float *probe_near(const ProbeGrid &g, V3 at) {
    auto index = [&](double p, float o, uint32_t n) {
        return (uint32_t)std::min((double)n - 1, std::max(0.0, std::floor((p - o) / g.spacing + 0.5)));
    };
    const uint32_t x = index(at.x, g.origin.x, g.count[0]), y = index(at.y, g.origin.y, g.count[1]),
                   z = index(at.z, g.origin.z, g.count[2]);
    return &g.values[(((size_t)z * g.count[1] + y) * g.count[0] + x) * 12];
}

/* In a closed room whose walls all glow, light gathers to emission / (1 - albedo);
 * four bounces give the first five terms of that series. */
void test_glowing_room() {
    BakeScene scene;
    add_object(&scene, box(v3(2, 1.5, 2), true), v3(0, 0, 0), 0.5f, 1.0f);
    const BakedLight l = baked(scene);
    float lowest = 1e9f, highest = 0;
    for (uint32_t t = 0; t < 12; ++t) {
        const float v = light_at(l, 0, t, 0.33f, 0.33f);
        lowest = std::min(lowest, v);
        highest = std::max(highest, v);
    }
    CHECK(lowest > 1.80f && highest < 2.08f, "a glowing room is not even: %.3f to %.3f, expected 1.94", lowest, highest);
    const float *probe = probe_near(l.probes, v3(0, 0, 0));
    CHECK(probe[3] > 1.75f && probe[3] < 2.15f, "the probe in it says %.3f", probe[3]);
    CHECK(std::fabs(probe[0]) + std::fabs(probe[1]) + std::fabs(probe[2]) < 0.15f, "and sees a direction");
}

/* A floor alone under the sky: the shader's hemisphere for "up". */
void test_open_floor() {
    BakeScene scene;
    add_object(&scene, box(v3(3, 0.1, 3), false), v3(0, 0, 0), 0.5f);
    scene.sky.above = { 0.2f, 0.4f, 0.8f };
    const BakedLight l = baked(scene);
    const float blue = light_at(l, 0, 6, 0.33f, 0.33f, 2);      /* triangles 6, 7: the top */
    CHECK(std::fabs(blue - 0.8f * (0.5f + 1.0f / 3)) < 0.02f, "sky on an open floor: %.3f", blue);
}

/* Sun on the floor under a table: dark below, and the echo reaches the wall. */
void test_shadow_and_echo() {
    BakeScene scene;
    add_object(&scene, box(v3(3, 0.1, 3), false), v3(0, -0.1, 0), 0.8f);
    add_object(&scene, box(v3(0.1, 1, 3), false), v3(-3.1, 1, 0), 0.8f);
    add_object(&scene, box(v3(1, 0.05, 1), false), v3(1.5, 0.4, 0), 0.8f);
    scene.sun = { 2, 2, 2 };
    const BakedLight l = baked(scene);
    /* top of the floor near 1.5, 0 against near -1.5, 0: both only see echoes */
    const float wall_low = light_at(l, 1, 2, 0.6f, 0.2f);
    CHECK(wall_low > 0.02f, "no echo of the sunlit floor on the wall: %.4f", wall_low);
    const float *near_floor = probe_near(l.probes, v3(-1.5, 0.3, 0));
    CHECK(near_floor[1] < 0, "light over a sunlit floor should come from below: %.3f", near_floor[1]);
}

void test_lamp_kinds() {
    BakeScene scene;
    add_object(&scene, box(v3(2, 0.1, 2), false), v3(0, 0, 0), 0.5f);
    BakeLamp lamp;
    lamp.position = v3(0, 1.1, 0);
    lamp.color = { 1, 1, 1 };
    lamp.range = 10;
    scene.lamps.push_back(lamp);
    CHECK(light_at(baked(scene), 0, 6, 0.5f, 0.0f) < 0.01f, "a live lamp must not be in the map twice");
    scene.lamps[0].full = true;
    const float middle = light_at(baked(scene), 0, 6, 0.5f, 0.0f);  /* on the diagonal: the centre */
    CHECK(std::fabs(middle - 1.0f) < 0.08f, "a lamp one metre above gives %.3f, expected 1", middle);
}

/* A softbox two metres wide, one metre up. The closed form for the point below the
 * middle of a rectangle (four corners of a by b at distance 1) says what it gets. */
void test_area_lamp() {
    BakeScene scene;
    add_object(&scene, box(v3(2, 0.1, 2), false), v3(0, 0, 0), 0.5f);
    BakeLamp lamp;
    lamp.position = v3(0, 1.1, 0);
    lamp.direction = v3(0, -1, 0);
    lamp.area = true;
    lamp.half_right = v3(1, 0, 0);
    lamp.half_up = v3(0, 0, 0.5);
    lamp.color = { 1, 1, 1 };
    lamp.range = 100;
    lamp.full = true;
    scene.lamps.push_back(lamp);
    const double a = 1, b = 0.5, ra = std::sqrt(1 + a * a), rb = std::sqrt(1 + b * b);
    const double corner = (a / ra * std::atan(b / ra) + b / rb * std::atan(a / rb)) / (2 * 3.14159265);
    const double expected = 4 * corner * 3.14159265 / (4 * a * b);
    const float middle = light_at(baked(scene), 0, 6, 0.5f, 0.0f);
    CHECK(std::fabs(middle - expected) < 0.05 * expected, "under a softbox: %.3f, expected %.3f", middle, expected);
    scene.lamps[0].direction = v3(0, 1, 0);
    CHECK(light_at(baked(scene), 0, 6, 0.5f, 0.0f) < 0.001f, "a softbox shines to its back");
    const uint64_t key = bake_key(scene);
    scene.lamps[0].half_up.z = 0.6;
    CHECK(bake_key(scene) != key, "a larger softbox did not change the key");
}

/* The floor under a box standing on it must not bleed out as a dark rim. */
void test_no_dark_rim() {
    BakeScene scene;
    add_object(&scene, box(v3(2, 0.1, 2), false), v3(0, -0.1, 0), 0.5f);
    add_object(&scene, box(v3(0.33, 0.5, 0.33), false), v3(0, 0.5, 0), 0.5f);
    scene.sky.above = scene.sky.below = { 1, 1, 1 };
    const BakedLight l = baked(scene);
    const float under = light_at(l, 0, 6, 0.5f, 0.0f);
    CHECK(under > 0.2f, "texels under the box are black: %.3f", under);
}

/* Half in the shadow of a square lampshade: places that mirror each other over
 * the diagonal are lit alike, unless too few rays asked for the lamp. */
void test_even_half_shadow() {
    BakeScene scene;
    add_object(&scene, box(v3(1.5, 1.25, 1.5), true), v3(0, 0, 0), 0.0f);
    add_object(&scene, box(v3(0.15, 0.08, 0.15), false), v3(0, 0.5, 0), 0.0f);
    BakeLamp lamp;
    lamp.position = v3(0, 0.3, 0);
    lamp.color = { 1, 1, 1 };
    lamp.range = 10;
    lamp.full = true;
    scene.lamps.push_back(lamp);
    const BakedLight l = baked(scene);
    float apart = 0, all = 0;
    for (float a = 0.2f; a < 0.5f; a += 0.03f)
        for (float b = 0.02f; b < 0.2f; b += 0.03f) {
            const float here = light_at(l, 0, 6, a, b), there = light_at(l, 0, 6, 1 - a - b, b);
            apart += std::fabs(here - there);
            all += here + there;
        }
    CHECK(all > 1 && apart / all < 0.08f, "the half shadow is blotchy: mirrored places differ by %.3f", apart / all);
}

void test_same_bytes_everywhere() {
    BakeScene scene;
    add_object(&scene, box(v3(2, 1.5, 2), true), v3(0, 0, 0), 0.5f, 0.2f);
    add_object(&scene, box(v3(0.4, 0.4, 0.4), false), v3(0.5, -1.1, 0.3), 0.7f);
    scene.settings.samples = 64;
    daipar::set_workers(1);
    const std::vector<uint8_t> one = write_light(baked(scene));
    daipar::set_workers(7);
    const std::vector<uint8_t> seven = write_light(baked(scene));
    daipar::set_workers(0);
    CHECK(one == seven, "the result depends on the number of cores");

    const uint64_t key = bake_key(scene);
    scene.objects[1].albedo.g += 0.01f;
    CHECK(bake_key(scene) != key, "a new colour did not change the key");
}

void test_file() {
    BakeScene scene;
    add_object(&scene, box(v3(1, 1, 1), false), v3(0, 0, 0), 0.5f, 0.1f);
    const BakedLight l = baked(scene);
    std::vector<uint8_t> file = write_light(l);
    BakedLight back;
    std::string error;
    CHECK(read_light(file.data(), file.size(), &back, &error), "cannot read its own file: %s", error.c_str());
    CHECK(back.irradiance == l.irradiance && back.probes.values == l.probes.values && back.parts.size() == 1,
          "the file lost something");
    CHECK(!read_light(file.data(), file.size() / 2, &back, &error), "half a file was accepted");
    file[8] = 99;
    CHECK(!read_light(file.data(), file.size(), &back, &error), "a future version was accepted");
    CHECK(light_path("scenes/a.b/room.scene") == "scenes/a.b/room.light" && light_path("a.b/room") == "a.b/room.light",
          "light_path");
    for (float v : { 0.0f, 0.001f, 0.37f, 1.0f, 511.9f, 60000.0f }) {
        const float rgb[3] = { v, v * 0.5f, 0 };
        float out[3];
        unpack_rgb9e5(pack_rgb9e5(rgb), out);
        CHECK(std::fabs(out[0] - v) <= v / 256 && std::fabs(out[1] - v / 2) <= v / 256, "%g came back as %g", v, out[0]);
    }
}

/* Two lamps in groups of their own: the plain map and both groups add up to the
 * bake of everything, and the groups come back from the file. */
void test_lamp_groups() {
    BakeScene all;
    add_object(&all, box(v3(2, 0.1, 2), false), v3(0, 0, 0), 0.5f);
    for (int i = 0; i < 2; ++i) {
        BakeLamp lamp;
        lamp.position = v3(i - 0.5, 1.1, 0);
        lamp.color = { 1, 1, 1 };
        lamp.range = 10;
        lamp.full = true;
        all.lamps.push_back(lamp);
    }
    BakeScene grouped = all;
    grouped.groups = { "left", "right" };
    grouped.lamps[0].group = 0;
    grouped.lamps[1].group = 1;
    CHECK(bake_key(grouped) != bake_key(all), "groups did not change the key");
    const BakedLight whole = baked(all), apart = baked(grouped);
    CHECK(apart.groups.size() == 2 && apart.groups[0].power == 1, "%zu groups", apart.groups.size());
    BakedLight left = apart, right = apart;
    left.irradiance = apart.groups[0].irradiance;
    right.irradiance = apart.groups[1].irradiance;
    const float one = light_at(whole, 0, 6, 0.5f, 0.0f), plain = light_at(apart, 0, 6, 0.5f, 0.0f),
                sum = plain + light_at(left, 0, 6, 0.5f, 0.0f) + light_at(right, 0, 6, 0.5f, 0.0f);
    CHECK(plain < 0.01f, "the grouped lamps are in the plain map too: %.3f", plain);
    CHECK(std::fabs(sum - one) < 0.03f * one, "apart %.3f, together %.3f", sum, one);
    const std::vector<uint8_t> file = write_light(apart);
    BakedLight back;
    std::string error;
    CHECK(read_light(file.data(), file.size(), &back, &error) && back.groups.size() == 2 &&
          back.groups[1].name == "right" && back.groups[1].irradiance == apart.groups[1].irradiance &&
          back.groups[1].probes == apart.groups[1].probes, "groups and the file: %s", error.c_str());
}

void test_unwrappable_mesh_is_skipped() {
    BakeScene scene;
    add_object(&scene, box(v3(1, 1, 1), false), v3(0, 0, 0), 0.5f);
    BakeShape flat = box(v3(1, 1, 1), false);
    for (V3 &p : flat.levels[0].pos) p = v3(0, 0, 0);        /* no area: no chart */
    add_object(&scene, flat, v3(4, 0, 0), 0.5f);
    BakeObject again = scene.objects.back();                 /* a second object of the same shape */
    again.identity.node = 3;
    scene.objects.push_back(again);
    BakedLight light;
    BakeReport report;
    std::string error;
    CHECK(bake(scene, &light, &report, &error), "did not bake: %s", error.c_str());
    CHECK(report.mapped == 1 && report.unmapped == 2, "%u mapped, %u not", report.mapped, report.unmapped);
    CHECK(light.parts.size() == 1, "%zu parts", light.parts.size());
    CHECK(report.skipped.size() == 2 && report.skipped[0].object == 1 && !report.skipped[0].reason.empty(),
          "%zu skipped", report.skipped.size());
}

} // namespace

int main() {
    test_glowing_room();
    test_open_floor();
    test_shadow_and_echo();
    test_lamp_kinds();
    test_area_lamp();
    test_no_dark_rim();
    test_even_half_shadow();
    test_same_bytes_everywhere();
    test_file();
    test_lamp_groups();
    test_unwrappable_mesh_is_skipped();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
