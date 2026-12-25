// Daidalos - the land of a scene without a GPU: fields, heights, places.
//
//   ./build/test_land
//
//   [1] every field of the component table survives the scene file
//   [2] heights keep 16 bits, pictures that are not square cover the ground
//   [3] the ground answers on the triangles the physics collides with
//   [4] rules give the same places again and keep to slope, height and water
//   [5] a file of places, and what is wrong with a bad one
//   [6] the colours of a painted sky as text
//   [7] the outline of a plate that glows, read from its triangles

#include "daidalos.h"
#include "dai_node_fields.h"
#include "game/glow_plate.hpp"
#include "land/heightmap.hpp"
#include "land/scatter_rules.hpp"
#include "land/sky_stops.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

using namespace dailand;

// A grey 16 bit PNG with stored (uncompressed) blocks, written by hand: the
// engine's own writer knows 8 bit only.
static std::vector<uint8_t> grey16_png(uint32_t w, uint32_t h, const std::vector<uint16_t> &grey) {
    std::vector<uint8_t> out{ 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    const auto be32 = [](std::vector<uint8_t> &to, uint32_t v) {
        for (int s = 24; s >= 0; s -= 8) to.push_back((uint8_t)(v >> s));
    };
    const auto chunk = [&](const char *type, const std::vector<uint8_t> &data) {
        be32(out, (uint32_t)data.size());
        std::vector<uint8_t> body(type, type + 4);
        body.insert(body.end(), data.begin(), data.end());
        uint32_t crc = 0xFFFFFFFFu;
        for (uint8_t b : body) {
            crc ^= b;
            for (int i = 0; i < 8; ++i) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1)));
        }
        out.insert(out.end(), body.begin(), body.end());
        be32(out, ~crc);
    };
    std::vector<uint8_t> head, raw, packed{ 0x78, 0x01 };
    be32(head, w); be32(head, h);
    for (uint8_t b : { 16, 0, 0, 0, 0 }) head.push_back(b);
    for (uint32_t y = 0; y < h; ++y) {
        raw.push_back(0);
        for (uint32_t x = 0; x < w; ++x) {
            raw.push_back((uint8_t)(grey[y * w + x] >> 8));
            raw.push_back((uint8_t)grey[y * w + x]);
        }
    }
    const uint16_t n = (uint16_t)raw.size();        // one block holds 65535 bytes
    for (int b : { 1, n & 255, n >> 8, ~n & 255, (~n >> 8) & 255 }) packed.push_back((uint8_t)b);
    packed.insert(packed.end(), raw.begin(), raw.end());
    uint32_t a = 1, b = 0;
    for (uint8_t v : raw) { a = (a + v) % 65521; b = (b + a) % 65521; }
    be32(packed, b << 16 | a);
    chunk("IHDR", head);
    chunk("IDAT", packed);
    chunk("IEND", {});
    return out;
}

static void check_fields() {
    std::printf("[1] scene file\n");
    dai_doc *doc = dai_doc_create();
    dai_node_desc r = dai_node_desc_default();
    std::snprintf(r.name, sizeof(r.name), "Everything");
    int n = 0;
    for (const dainode::Field &f : dainode::kFields) {
        ++n;
        if (f.kind == dainode::Kind::INTEGER) *dainode::at<int>(r, f) = n;
        if (f.kind == dainode::Kind::NUMBER) *dainode::at<float>(r, f) = (float)n + 0.25f;
        if (f.kind == dainode::Kind::VECTOR) *dainode::at<dai_vec3>(r, f) = { (float)n, 0.5f, -1.0f };
        if (f.kind == dainode::Kind::TEXT) std::snprintf(dainode::at<char>(r, f), f.size, "land/file %d.png", n);
    }
    const dai_node node = dai_doc_add(doc, &r);
    std::vector<char> text(dai_doc_to_text(doc, nullptr, 0) + 1);
    dai_doc_to_text(doc, text.data(), text.size());
    dai_doc *again = dai_doc_create();
    char err[256] = { 0 };
    CHECK(dai_doc_from_text(again, text.data(), std::strlen(text.data()), err, sizeof(err)) == DAI_OK, "%s", err);
    dai_node_desc back{};
    CHECK(dai_doc_get(again, dai_doc_find(again, "Everything"), &back) == DAI_OK, "node %u is gone", (unsigned)node);
    for (const dainode::Field &f : dainode::kFields)
        CHECK(!std::memcmp(dainode::at<char>(r, f), dainode::at<char>(back, f),
                           f.kind == dainode::Kind::TEXT ? std::strlen(dainode::at<char>(r, f)) + 1 : f.size),
              "%s did not survive", f.key);
    dai_doc_destroy(again);
    dai_doc_destroy(doc);
}

static void check_heights() {
    std::printf("[2] heights\n");
    // a ramp whose steps an 8 bit reader could not tell apart
    const uint32_t w = 5, h = 3;
    std::vector<uint16_t> grey;
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) grey.push_back((uint16_t)(1000 + x * 4 + y));
    const std::vector<uint8_t> png = grey16_png(w, h, grey);
    Heights map;
    std::string error;
    CHECK(read_heights("a.png", png.data(), png.size(), { 80, 0, 65535 }, &map, &error), "%s", error.c_str());
    CHECK(map.samples == 5 && std::fabs(map.spacing - 20) < 1e-5f, "%u samples, %g m", map.samples, map.spacing);
    CHECK(std::fabs(map.lowest - 1000) < 0.01f && std::fabs(map.highest - 1018) < 0.01f, "%g to %g", map.lowest, map.highest);
    CHECK(std::fabs(map.values[1 * 5 + 1] - 1004.5f) < 0.01f, "row between two source rows: %g", map.values[6]);

    const std::vector<float> raw{ 1, 2, 3, 4, 5, 6, 7, 8, 9.5f };
    const uint8_t *bytes = (const uint8_t *)raw.data();
    CHECK(read_heights("a.r32", bytes, 36, {}, &map, &error) && map.samples == 3 && map.values[8] == 9.5f && map.spacing == 1,
          "raw floats: %s", error.c_str());
    CHECK(!read_heights("a.r32", bytes, 32, {}, &map, &error) && !error.empty(), "8 values are no square");
}

static Heights rough_map() {
    Heights map;
    map.samples = 33;
    map.spacing = 2;
    for (uint32_t z = 0; z < 33; ++z)
        for (uint32_t x = 0; x < 33; ++x) map.values.push_back(3 * std::sin(x * 0.9f) * std::cos(z * 0.7f) + 0.1f * x);
    return map;
}

static void check_ground() {
    std::printf("[3] ground\n");
    const Heights map = rough_map();
    const Ground ground{ &map, { 10, 5, -20 } };
    float y = 0;
    CHECK(!ground.height_at(10 + 33, -20, &y) && !Ground().height_at(0, 0, &y), "there is no ground beside it");
    CHECK(ground.height_at(ground.origin().x + 6, ground.origin().z + 4, &y) &&
          std::fabs(y - 5 - map.values[2 * 33 + 3]) < 1e-4f, "on a sample: %g", y);

    dai_config config{};
    config.backend = DAI_PHYSICS_TALOS;
    dai_world *world = nullptr;
    if (dai_create(&config, &world) != DAI_OK) { std::printf("  no physics backend, collision skipped\n"); return; }
    const dai_terrain_shape shape{ map.values.data(), map.samples, map.spacing, ground.origin(), 0.6f, 0, 0, 0, 0 };
    CHECK(dai_world_set_terrain(world, &shape) == DAI_OK, "terrain refused");
    int asked = 0, close = 0;
    for (float z = -45; z < 5; z += 3.7f)
        for (float x = -15; x < 35; x += 3.1f) {
            dai_ray_hit hit{};
            if (!ground.height_at(x, z, &y) || !dai_raycast(world, { x, 50, z }, { 0, -1, 0 }, 100, &hit)) continue;
            ++asked;
            close += std::fabs(hit.point.y - y) < 0.01f;
        }
    CHECK(asked > 100 && close == asked, "%d of %d rays hit the asked height", close, asked);
    dai_destroy(world);
}

static void check_rules() {
    std::printf("[4] rules\n");
    const Heights map = rough_map();
    const Ground ground{ &map, { 0, 0, 0 } };
    dai_water_desc water{};
    water.level = 0.5f;
    water.min_x = water.min_z = -40;
    water.max_x = water.max_z = 0;
    ScatterRules rules;
    rules.density = 4000;
    rules.size_x = rules.size_z = 64;
    rules.slope = 35;
    rules.low = -1;
    rules.high = 3;
    rules.smallest = 0.5f;
    rules.largest = 2;
    rules.tint = 0.4f;
    rules.water = &water;
    float density = 0;
    const std::vector<dai_scatter_place> places = scatter_by_rule(rules, ground, {}, &density);
    CHECK(places.size() > 300 && places.size() < 1640 && density == rules.density, "%zu places", places.size());
    int broken = 0;
    for (const dai_scatter_place &p : places) {
        float y = 0;
        const bool stands = ground.height_at(p.position.x, p.position.z, &y) && std::fabs(y - p.position.y) < 1e-3f;
        const bool dry = p.position.x > 0 || p.position.z > 0 || p.position.y >= water.level;
        const bool sized = p.scale >= 0.5f && p.scale <= 2 && p.tint >= 0.6f && p.tint <= 1.4f;
        broken += !stands || !dry || !sized || y < -1 || y > 3 || ground.steepness_at(p.position.x, p.position.z) > 35;
    }
    CHECK(broken == 0, "%d places break a rule", broken);

    const std::vector<dai_scatter_place> same = scatter_by_rule(rules, ground, {}, &density);
    CHECK(same.size() == places.size() && !std::memcmp(same.data(), places.data(), same.size() * sizeof(same[0])),
          "the same rules gave other places");
    ScatterRules half = rules;
    half.size_x = 32;
    size_t kept = 0;
    for (const dai_scatter_place &p : scatter_by_rule(half, ground, {}, &density))
        kept += std::any_of(places.begin(), places.end(), [&](const dai_scatter_place &q) { return !std::memcmp(&p, &q, sizeof(p)); });
    CHECK(kept == scatter_by_rule(half, ground, {}, &density).size() && kept > 0, "a smaller area moved the copies");

    rules.size_x = rules.size_z = 60000;
    rules.density = 1000;
    scatter_by_rule(rules, Ground(), {}, &density);
    CHECK(density < 1000, "36 million copies were allowed");
}

static void check_places() {
    std::printf("[5] places\n");
    const std::string good = "# x y z yaw scale width lean\n1 2 3 90 1.5 0.8 0 180\n\n  -4 0 2.5  # one without a turn\n";
    std::vector<dai_scatter_place> places;
    std::string error;
    CHECK(read_places(good.c_str(), good.size(), { 10, 0, 0 }, 0, &places, &error) && places.size() == 2, "%s", error.c_str());
    CHECK(places.size() == 2 && places[0].position.x == 11 && std::fabs(places[0].yaw - 1.5708f) < 1e-3f &&
          places[0].scale == 1.5f && places[1].scale == 1 && places[1].tint == 1, "values");
    CHECK(places.size() == 2 && places[0].width == 0.8f && std::fabs(places[0].lean_z - 3.1416f) < 1e-3f &&
          places[1].width == 1 && places[1].lean_x == 0, "width and lean");
    const std::string bad = "1 2 3\n4 five 6\n";
    CHECK(!read_places(bad.c_str(), bad.size(), {}, 0, &places, &error) && error.find("line 2") == 0, "%s", error.c_str());
}

static void check_sky() {
    std::printf("[6] sky colours\n");
    dai_sky_stop stops[DAI_SKY_STOPS];
    uint32_t count = 0;
    std::string error;
    CHECK(read_sky_stops("0:1,0.5,0.25;0.3:0,0,2", stops, &count, &error) && count == 2, "%s", error.c_str());
    CHECK(stops[0].color.y == 0.5f && stops[1].up == 0.3f && stops[1].color.z == 2, "values");
    CHECK(read_sky_stops("", stops, &count, &error) && count == 0, "nothing is no colour");
    for (const char *bad : { "0:1,2", "0.4:1,1,1;0.1:1,1,1", "0:1,1,1;blue", "0:1,1,1,1" })
        CHECK(!read_sky_stops(bad, stops, &count, &error) && !error.empty(), "'%s' was taken", bad);
    std::string many;
    for (int i = 0; i <= DAI_SKY_STOPS; ++i) many += (i ? ";0." : "0.") + std::to_string(10 + i) + ":1,1,1";
    CHECK(!read_sky_stops(many.c_str(), stops, &count, &error), "more colours than fit");
}

// An L with a hole, 0.5 deep, its front at z = 1: two triangles per cell, no
// vertex shared.
static void add_front(float x, float y, float z, bool front, std::vector<dai_vec3> *points, std::vector<uint32_t> *indices) {
    const dai_vec3 at[4] = { { x, y, z }, { x + 1, y, z }, { x + 1, y + 1, z }, { x, y + 1, z } };
    for (int k : { 0, 1, 2, 0, 2, 3 }) {
        indices->push_back((uint32_t)points->size());
        points->push_back(at[front ? k : 3 - k]);
    }
}

static void check_glow_plate() {
    std::printf("[7] glowing plate\n");
    std::vector<dai_vec3> points;
    std::vector<uint32_t> indices;
    for (int y = 0; y < 5; ++y)
        for (int x = 0; x < 3; ++x) {
            if (x == 1 && y == 1) continue;
            add_front((float)x, (float)y, 1.0f, true, &points, &indices);
            add_front((float)x, (float)y, 0.5f, false, &points, &indices);
        }
    add_front(3, 0, 1.0f, true, &points, &indices);
    daigame::GlowPlate plate;
    CHECK(daigame::read_glow_plate(points, indices, &plate), "not read");
    CHECK(std::fabs(plate.area - 16) < 1e-3f, "the hole is not part of the outline: area %g", (double)plate.area);
    CHECK(plate.extent == 5 && plate.depth == 0.5f, "size %g, depth %g", (double)plate.extent, (double)plate.depth);
    CHECK(plate.middle.x == 2 && plate.middle.y == 2.5f && plate.middle.z == 0.75f, "middle");
    std::vector<dai_vec3> away = points;
    for (dai_vec3 &p : away) p = dai_vec3{ p.z, p.y, p.x };
    CHECK(!daigame::read_glow_plate(away, indices, &plate), "a plate that faces +x has no front here");
}

int main() {
    check_fields();
    check_heights();
    check_ground();
    check_rules();
    check_places();
    check_sky();
    check_glow_plate();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
