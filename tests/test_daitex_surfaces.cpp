// What the surfaces are made of: scales, cells, scattered pieces, height
// blending, edges, channels, glow - and the templates that ship.
//
//   ./build/test_daitex_surfaces
//
// The file format and the older nodes are tests/test_daitex.cpp.

#include "dai_daitex.h"
#include "dai_parallel.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t SIZE = 64;

std::string graph(const std::string &nodes, const std::string &out, const std::string &head = "") {
    return "{ \"daitex\": 1, \"resolution\": " + std::to_string(SIZE) + ", \"seed\": 7, " + head + "\"nodes\": [ " +
           nodes + " ], \"out\": { " + out + " } }";
}

daitex::Graph parsed(const std::string &text) {
    daitex::Graph g;
    std::string err;
    CHECK(daitex::parse(text.c_str(), &g, &err), "did not parse: %s\n%s", err.c_str(), text.c_str());
    return g;
}

daitex::Surface surface(const std::string &nodes, const std::string &out, const std::string &head = "") {
    daitex::Surface s;
    CHECK(daitex::evaluate(parsed(graph(nodes, out, head)), &s), "did not evaluate: %s", nodes.c_str());
    return s;
}

daitex::Bake baked(const std::string &text) {
    daitex::Bake b;
    CHECK(daitex::bake(parsed(text), &b), "did not bake: %s", text.c_str());
    return b;
}

struct Range { float lo = 1e9f, hi = -1e9f, mean = 0; };

Range range(const daitex::Field &f, uint32_t size) {
    Range r;
    const size_t count = (size_t)size * size;
    double sum = 0;
    for (size_t i = 0; i < count; ++i) {
        const float v = f.at(i);
        r.lo = std::fmin(r.lo, v);
        r.hi = std::fmax(r.hi, v);
        sum += v;
    }
    r.mean = (float)(sum / count);
    return r;
}

std::set<float> values(const daitex::Field &f, uint32_t size) {
    std::set<float> out;
    for (size_t i = 0; i < (size_t)size * size; ++i) out.insert(f.at(i));
    return out;
}

// The largest step between neighbours, and the largest one across the border.
void steps(const daitex::Field &f, uint32_t size, float *inside, float *across) {
    *inside = *across = 0;
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x) {
            const float here = f.at((size_t)y * size + x);
            const float right = std::fabs(here - f.at((size_t)y * size + (x + 1) % size));
            const float down = std::fabs(here - f.at((size_t)((y + 1) % size) * size + x));
            float &h = x + 1 == size ? *across : *inside, &v = y + 1 == size ? *across : *inside;
            h = std::fmax(h, right);
            v = std::fmax(v, down);
        }
}

const char *const GENERATORS[] = {
    R"({ "id": "n", "type": "noise", "kind": "perlin", "params": { "cells": 4, "cells_y": 6, "octaves": 3 } })",
    R"({ "id": "n", "type": "noise", "kind": "ridged", "params": { "cells": 4, "octaves": 4 } })",
    R"({ "id": "n", "type": "cells", "params": { "cells": 5, "cells_y": 3 } })",
    R"({ "id": "n", "type": "scales", "params": { "rows": 6, "cols": 5 } })",
    R"({ "id": "n", "type": "scatter", "kind": "needle", "params": { "cells": 6, "width": 0.2 } })",
    R"({ "id": "n", "type": "scatter", "kind": "leaf", "params": { "cells": 6, "width": 0.3 } })",
    R"({ "id": "n", "type": "scatter", "kind": "chip", "params": { "cells": 6, "width": 0.5 } })",
};

void test_generators_fill_the_range_and_tile() {
    for (const char *node : GENERATORS) {
        const daitex::Surface s = surface(node, R"("height": "n")");
        const Range r = range(s.height, SIZE);
        CHECK(r.lo >= 0 && r.hi <= 1 && r.hi - r.lo > 0.4f, "range %f..%f: %s", r.lo, r.hi, node);
        float inside, across;
        steps(s.height, SIZE, &inside, &across);
        CHECK(across <= inside + 1e-4f, "a seam of %f at the border, %f inside: %s", across, inside, node);
    }
}

void test_ridged_noise_has_sharp_crests() {
    const char *ridged = R"({ "id": "n", "type": "noise", "kind": "ridged", "params": { "cells": 3 } })";
    const char *perlin = R"({ "id": "n", "type": "noise", "kind": "perlin", "params": { "cells": 3 } })";
    auto near_top = [](const char *node) {
        const daitex::Surface s = surface(node, R"("height": "n")");
        const float top = range(s.height, SIZE).hi;
        int count = 0;
        for (size_t i = 0; i < (size_t)SIZE * SIZE; ++i) count += s.height.at(i) > top - 0.02f;
        return count;
    };
    CHECK(near_top(ridged) > 0 && range(surface(ridged, R"("height": "n")").height, SIZE).mean > 0.5f,
          "ridged noise lies low, its crests are not where perlin noise crosses its middle (%d, %d)",
          near_top(ridged), near_top(perlin));
}

void test_cells_name_every_cell_once() {
    const daitex::Surface s = surface(R"({ "id": "n", "type": "cells", "params": { "cells": 4, "cells_y": 3 } })",
                                      R"("height": "n.id", "roughness": "n.edge", "occlusion": "n.distance")");
    const size_t ids = values(s.height, SIZE).size();
    CHECK(ids > 6 && ids <= 12, "%zu ids in 4 x 3 cells", ids);
    // F2 - F1 is zero exactly where two cells meet, which is where the id jumps.
    int borders = 0;
    bool open = false;
    for (uint32_t y = 0; y < SIZE; ++y)
        for (uint32_t x = 0; x + 1 < SIZE; ++x) {
            const size_t i = (size_t)y * SIZE + x;
            if (s.height.at(i) == s.height.at(i + 1)) continue;
            ++borders;
            open = open || std::fmin(s.roughness.at(i), s.roughness.at(i + 1)) > 0.25f;
        }
    CHECK(borders > 20 && !open, "%d borders, and the edge channel is not dark on one of them", borders);
}

void test_scales_rise_towards_the_tip() {
    const daitex::Surface s = surface(
        R"({ "id": "n", "type": "scales", "params": { "rows": 4, "cols": 4, "jitter": 0, "keel": 0 } })",
        R"("height": "n.height", "roughness": "n.id", "occlusion": "n.edge")");
    CHECK(values(s.roughness, SIZE).size() == 16, "%zu scales in 4 rows of 4", values(s.roughness, SIZE).size());
    const Range edge = range(s.occlusion, SIZE);
    CHECK(edge.lo < 0.1f && edge.hi > 0.5f, "the rim channel runs %f..%f", edge.lo, edge.hi);
    // Down the middle of a column a scale climbs slowly and drops off its tip.
    int climbs = 0, drops = 0;
    for (uint32_t y = 0; y < SIZE; ++y) {
        const float step = s.height.at((size_t)((y + 1) % SIZE) * SIZE + SIZE / 8) - s.height.at((size_t)y * SIZE + SIZE / 8);
        climbs += step > 0;
        drops += step < 0;
    }
    CHECK(climbs > drops, "a scale climbs over %d rows and falls over %d", climbs, drops);
}

void test_scatter_leaves_ground_between_the_pieces() {
    const daitex::Surface s = surface(
        R"({ "id": "n", "type": "scatter", "kind": "chip", "params": { "cells": 4, "density": 1, "length": 0.6, "width": 0.4 } })",
        R"("height": "n")");
    int bare = 0;
    for (size_t i = 0; i < (size_t)SIZE * SIZE; ++i) bare += s.height.at(i) == 0;
    CHECK(bare > 400 && bare < 4000, "%d of 4096 pixels are bare ground", bare);
}

void test_height_blend_fills_the_pits_first() {
    const std::string nodes =
        R"({ "id": "ground", "type": "gradient", "kind": "x" }, { "id": "sand", "type": "const", "params": { "value": 0.5 } },
           { "id": "over", "type": "height_blend", "in": "ground", "in_b": "sand", "params": { "cover": 0.5, "soft": 0.05 } })";
    const daitex::Surface s = surface(nodes, R"("height": "over.height", "roughness": "over.mask", "occlusion": "over.seam")");
    const size_t row = (size_t)SIZE * (SIZE / 2);
    CHECK(s.roughness.at(row + 2) == 1 && s.roughness.at(row + SIZE - 3) == 0,
          "sand on the pit %f, on the hill %f", s.roughness.at(row + 2), s.roughness.at(row + SIZE - 3));
    CHECK(s.height.at(row + SIZE - 3) > 0.9f && s.height.at(row + 2) >= 0.45f, "the joint height is not the higher one");
    const Range seam = range(s.occlusion, SIZE);
    CHECK(seam.lo == 0 && seam.hi > 0.9f, "the seam runs %f..%f", seam.lo, seam.hi);
}

void test_edges_tell_ridges_from_grooves() {
    auto at = [](const char *kind, bool ridge) {
        const std::string nodes = std::string(R"({ "id": "b", "type": "brick", "params": { "rows": 2, "cols": 1, "gap": )") +
            "0.1, \"shift\": 0, \"bevel\": 0 } }, { \"id\": \"e\", \"type\": \"edges\", \"kind\": \"" + kind +
            "\", \"in\": \"b\", \"params\": { \"radius\": 4 } }";
        const daitex::Surface s = surface(nodes, R"("height": "e", "roughness": "b")");
        float most = 0;
        for (size_t i = 0; i < (size_t)SIZE * SIZE; ++i)
            if ((s.roughness.at(i) > 0.5f) == ridge) most = std::fmax(most, s.height.at(i));
        return most;
    };
    CHECK(at("outer", true) > 0.5f && at("outer", false) == 0, "outer: %f on the brick, %f in the joint",
          at("outer", true), at("outer", false));
    CHECK(at("inner", false) > 0.5f && at("inner", true) == 0, "inner: %f in the joint, %f on the brick",
          at("inner", false), at("inner", true));
    CHECK(at("both", true) > 0.5f && at("both", false) > 0.5f, "both misses one side");
}

void test_warp_moves_and_a_middle_grey_does_not() {
    const std::string source = R"({ "id": "n", "type": "checker" }, )";
    const std::string still = source + R"({ "id": "by", "type": "const", "params": { "value": 0.5 } },
        { "id": "w", "type": "warp", "in": "n", "in_b": "by", "params": { "strength": 0.3 } })";
    const std::string moved = source + R"({ "id": "by", "type": "noise", "kind": "perlin" },
        { "id": "w", "type": "warp", "in": "n", "in_b": "by", "params": { "strength": 0.3 } })";
    const daitex::Surface a = surface(still, R"("height": "w", "roughness": "n")");
    const daitex::Surface b = surface(moved, R"("height": "w", "roughness": "n")");
    float still_by = 0, moved_by = 0;
    for (size_t i = 0; i < (size_t)SIZE * SIZE; ++i) {
        still_by += std::fabs(a.height.at(i) - a.roughness.at(i));
        moved_by += std::fabs(b.height.at(i) - b.roughness.at(i));
    }
    CHECK(still_by == 0 && moved_by > 100, "0.5 moved the picture by %f, noise by %f", still_by, moved_by);
}

void test_normals_come_from_the_height() {
    const std::string ramp = R"({ "id": "n", "type": "noise", "kind": "perlin", "params": { "cells": 4 } })";
    const daitex::Bake flat = baked(graph(ramp, R"("height": "n")"));
    const daitex::Bake steep = baked(graph(ramp, R"("height": "n")", R"("tiling_m": 1, "relief_m": 0.1, )"));
    bool level = true, tilted = false;
    for (size_t i = 0; i < flat.normal.size(); i += 4) {
        level = level && flat.normal[i] == 128 && flat.normal[i + 1] == 128;
        tilted = tilted || std::abs(steep.normal[i] - 128) > 20;
    }
    CHECK(level && tilted, "relief_m does not decide the normals (level %d, tilted %d)", level, tilted);
}

void test_glow_is_a_map_of_its_own() {
    const std::string lava = R"({ "id": "c", "type": "const", "rgb": [1, 0.4, 0] })";
    const daitex::Bake dark = baked(graph(lava, R"("base_color": "c")"));
    const daitex::Bake hot = baked(graph(lava, R"("base_color": "c", "emissive": "c")"));
    CHECK(dark.emissive.empty() && hot.emissive.size() == hot.base_color.size(), "the emissive map is not optional");
    CHECK(!hot.emissive.empty() && hot.emissive[0] == 255 && hot.emissive[1] == 102 && hot.emissive[2] == 0,
          "the glow is not the colour that was named");
    CHECK(daitex::digest(dark) != daitex::digest(hot), "the digest does not see the glow");
}

void test_odd_graphs_are_named() {
    struct { const char *node, *out, *word; } odd[] = {
        { R"({ "id": "n", "type": "noisy" })", R"("height": "n")", "noisy" },
        { R"({ "id": "n", "type": "noise", "params": { "cell": 4 } })", R"("height": "n")", "cell" },
        { R"({ "id": "n", "type": "const" }, { "id": "spare", "type": "const" })", R"("height": "n")", "spare" },
        { R"({ "id": "n", "type": "cells" })", R"("height": "n.rim")", "rim" },
    };
    for (const auto &o : odd) {
        const daitex::Graph g = parsed(graph(o.node, o.out));
        bool named = false;
        for (const std::string &w : g.warnings) named = named || w.find(o.word) != std::string::npos;
        CHECK(named, "no warning names \"%s\"", o.word);
    }
}

void test_templates() {
    std::set<uint64_t> digests;
    for (const daitex::Template &t : daitex::templates()) {
        daitex::Graph g;
        std::string err;
        CHECK(daitex::load_reference(t.name, "", &g, &err), "%s: %s", t.name, err.c_str());
        CHECK(g.warnings.empty(), "%s: %s", t.name, g.warnings.empty() ? "" : g.warnings[0].c_str());
        CHECK(g.relief_m > 0 && g.height.is_node, "%s has no height", t.name);
        for (const daitex::Node &n : g.nodes)
            for (const daitex::Param &p : n.params) {
                float lo, hi, step;
                CHECK(daitex::param_range(n.type.c_str(), p.key.c_str(), &lo, &hi, &step) && p.value >= lo && p.value <= hi,
                      "%s: %s.%s = %g cannot be set in the inspector", t.name, n.id.c_str(), p.key.c_str(), p.value);
            }
        g.resolution = 128;
        daitex::Bake b;
        CHECK(daitex::bake(g, &b), "%s did not bake", t.name);
        digests.insert(daitex::digest(b));
        daitex::Surface s;
        daitex::evaluate(g, &s);
        const Range height = range(s.height, s.size);
        CHECK(height.hi - height.lo > 0.4f, "%s uses only %f..%f of its height", t.name, height.lo, height.hi);
        float inside, across;
        steps(s.height, s.size, &inside, &across);
        CHECK(across <= inside + 1e-4f, "%s has a seam: %f against %f", t.name, across, inside);
    }
    CHECK(digests.size() == daitex::templates().size() && digests.size() >= 7, "%zu different templates", digests.size());
    daitex::Graph g;
    std::string err;
    CHECK(!daitex::load_reference("marble", "", &g, &err) && err.find("bark") != std::string::npos,
          "an unknown template is refused without naming the known ones: %s", err.c_str());
}

// The contract that lets maps be compared across machines: the same bytes from
// one core and from many, and the same bytes as when this line was written.
void test_the_same_bytes_from_any_number_of_cores() {
    const uint64_t SCALES_AT_128 = 0x5754b81d3ecfc23eull;
    for (const daitex::Template &t : daitex::templates()) {
        daitex::Graph g;
        daitex::load_reference(t.name, "", &g, nullptr);
        g.resolution = 128;
        uint64_t digests[3];
        const unsigned cores[3] = { 1, 3, 16 };
        for (int i = 0; i < 3; ++i) {
            daipar::set_workers(cores[i]);
            daitex::Bake b;
            daitex::bake(g, &b);
            digests[i] = daitex::digest(b);
        }
        CHECK(digests[0] == digests[1] && digests[0] == digests[2], "%s depends on the number of cores", t.name);
        if (!std::strcmp(t.name, "dragon_scales"))
            CHECK(digests[0] == SCALES_AT_128, "dragon_scales bakes to %016llx: a change to the baker changes every "
                  "baked map. If that is meant, raise BAKER_VERSION in maps.cpp and put the new number here.", (unsigned long long)digests[0]);
    }
    daipar::set_workers(0);
}

void test_only_a_change_is_baked() {
    const std::string path = "build/daitex_change.daitex";
    const std::string node = R"({ "id": "n", "type": "noise", "params": { "cells": 4 } })";
    daitex::Graph g = parsed(graph(node, R"("base_color": "n")"));
    for (const std::string &map : daitex::map_paths(g, path)) std::remove(map.c_str());
    auto bakes = [&](const daitex::Graph &wanted) {
        daitex::MapsResult result;
        std::string err;
        CHECK(daitex::update_maps(wanted, path, &result, &err), "%s", err.c_str());
        daitex::Bake b;
        daitex::bake(wanted, &b);
        CHECK(result.digest == daitex::digest(b), "the stamp names another digest");
        return result.baked;
    };
    CHECK(bakes(g) && !bakes(g), "a graph is baked once");
    std::remove(daitex::map_paths(g, path)[2].c_str());
    CHECK(bakes(g) && !bakes(g), "a missing map is baked again");
    daitex::Graph glowing = parsed(graph(node, R"("base_color": "n", "emissive": "n")"));
    CHECK(daitex::map_paths(glowing, path).size() == 4 && bakes(glowing) && !bakes(glowing), "a changed graph is baked");
    glowing.resolution = 32;
    CHECK(bakes(glowing) && !bakes(glowing), "another resolution is baked");
    std::vector<uint8_t> small;
    CHECK(daitex::preview(glowing, path, 8, &small) && small.size() == 8 * 8 * 4, "no preview from the files");
    for (const std::string &map : daitex::map_paths(glowing, path)) std::remove(map.c_str());
}

}  // namespace

int main() {
    test_generators_fill_the_range_and_tile();
    test_ridged_noise_has_sharp_crests();
    test_cells_name_every_cell_once();
    test_scales_rise_towards_the_tip();
    test_scatter_leaves_ground_between_the_pieces();
    test_height_blend_fills_the_pits_first();
    test_edges_tell_ridges_from_grooves();
    test_warp_moves_and_a_middle_grey_does_not();
    test_normals_come_from_the_height();
    test_glow_is_a_map_of_its_own();
    test_odd_graphs_are_named();
    test_templates();
    test_the_same_bytes_from_any_number_of_cores();
    test_only_a_change_is_baked();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
