// A .daitex that reads picture files, and one that bakes to a detail map.
//
//   ./build/test_daitex_pictures

#include "dai_daitex.h"
#include "dai_file.hpp"
#include "dai_png.hpp"
#include "gputex/compress.hpp"
#include "gputex/ktx2.hpp"
#include "gputex/mips.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const std::string FOLDER = "build";
const uint32_t EDGE = 64;
using Pixels = std::vector<uint8_t>;

// Left half red, right half blue; the lower half is see-through.
Pixels flag(uint32_t w, uint32_t h) {
    Pixels px((size_t)w * h * 4);
    for (uint32_t i = 0; i < w * h; ++i) {
        const bool left = i % w < w / 2;
        px[i * 4] = left ? 255 : 0;
        px[i * 4 + 2] = left ? 0 : 255;
        px[i * 4 + 3] = i / w < h / 2 ? 255 : 0;
    }
    return px;
}

void write_file(const std::string &name, const Pixels &bytes) {
    FILE *f = daifile::open((FOLDER + "/" + name).c_str(), "wb");
    std::fwrite(bytes.data(), 1, bytes.size(), f);
    std::fclose(f);
}

void write_ktx2(const std::string &name, const Pixels &rgba, uint32_t w, uint32_t h, bool blocks) {
    const gputex::TextureData plain = gputex::build_mips(rgba.data(), w, h, gputex::Content::COLOUR);
    write_file(name, gputex::write_ktx2(blocks ? gputex::compress(plain, gputex::Format::BC7) : plain));
}

std::string graph(const std::string &nodes, const std::string &out, const std::string &head = "") {
    return "{ \"daitex\": 1, \"resolution\": " + std::to_string(EDGE) + ", " + head + "\"nodes\": [ " + nodes +
           " ], \"out\": { " + out + " } }";
}

bool parse(const std::string &text, daitex::Graph *g, std::string *err) {
    return daitex::parse(text.c_str(), text.size(), FOLDER, g, err);
}

daitex::Bake baked(const std::string &text) {
    daitex::Graph g;
    std::string err;
    CHECK(parse(text, &g, &err), "%s", err.c_str());
    CHECK(g.warnings.empty(), "%s", g.warnings.empty() ? "" : g.warnings[0].c_str());
    daitex::Bake b;
    CHECK(daitex::bake(g, &b), "did not bake");
    return b;
}

std::string image(const std::string &file, const std::string &more = "") {
    return "{ \"id\": \"pic\", \"type\": \"image\", \"file\": \"" + file + "\"" + more + " }";
}

bool is(const Pixels &map, uint32_t x, uint32_t y, int r, int g, int b, int slack = 1) {
    const uint8_t *p = &map[((size_t)y * EDGE + x) * 4];
    return std::abs(p[0] - r) <= slack && std::abs(p[1] - g) <= slack && std::abs(p[2] - b) <= slack;
}

void test_every_kind_of_file() {
    daiimg::write_png_rgb((FOLDER + "/pic_flag.png").c_str(), flag(40, 24).data(), 40, 24);
    write_ktx2("pic_plain.ktx2", flag(40, 24), 40, 24, false);
    write_ktx2("pic_blocks.ktx2", flag(40, 24), 40, 24, true);
    for (const char *file : { "pic_flag.png", "../assets/test/flag.jpg", "pic_plain.ktx2", "pic_blocks.ktx2" }) {
        const Pixels map = baked(graph(image(file), R"("base_color": "pic")")).base_color;
        CHECK(is(map, 8, 8, 255, 0, 0, 3) && is(map, 56, 8, 0, 0, 255, 3), "%s does not cover the tile", file);
    }
}

void test_place_and_alpha() {
    const std::string place = R"(, "params": { "x": 0.25, "y": 0.25, "width": 0.5, "height": 0.5 })";
    const daitex::Bake b = baked(graph(image("pic_plain.ktx2", place) + ", " +
        R"({ "id": "mask", "type": "image", "kind": "alpha", "file": "pic_plain.ktx2", "params": { "x": 0.25, "y": 0.25, "width": 0.5, "height": 0.5 } },
           { "id": "wall", "type": "const", "rgb": [0, 1, 0] },
           { "id": "sign", "type": "mix", "in": "wall", "in_b": "pic", "fac": "mask" })", R"("base_color": "sign")"));
    CHECK(is(b.base_color, 2, 2, 0, 255, 0) && is(b.base_color, 61, 20, 0, 255, 0), "the sign reaches beside its place");
    CHECK(is(b.base_color, 22, 20, 255, 0, 0) && is(b.base_color, 42, 20, 0, 0, 255), "the sign is not in its place");
    CHECK(is(b.base_color, 22, 45, 0, 255, 0), "the wall does not show where the sign is see-through");
}

/* Two by two copies of the picture instead of one. */
void test_a_picture_repeats() {
    const Pixels once = baked(graph(image("pic_plain.ktx2"), R"("base_color": "pic")")).base_color;
    const Pixels twice = baked(graph(image("pic_plain.ktx2", R"(, "params": { "repeat": 2 })"), R"("base_color": "pic")")).base_color;
    const uint32_t half = EDGE / 2;
    bool alike = true, differs = false;
    for (uint32_t y = 0; y < half; ++y)
        for (uint32_t x = 0; x < half; ++x) {
            const uint8_t *here = &twice[(y * EDGE + x) * 4], *there = &twice[((y + half) * EDGE + x + half) * 4];
            alike = alike && std::equal(here, here + 3, there);
            differs = differs || !std::equal(here, here + 3, &once[(y * EDGE + x) * 4]);
        }
    CHECK(alike, "the copies are not alike");
    CHECK(differs, "the picture is as large as without a repeat");
}

// Half black, half white in every pixel: as light that is 188, as a number 128.
void test_colour_is_averaged_as_light() {
    Pixels stripes((size_t)EDGE * 8 * EDGE * 8 * 4, 255);
    for (size_t i = 0; i < stripes.size() / 4; ++i) for (int c = 0; c < 3; ++c) stripes[i * 4 + c] = i % 2 ? 255 : 0;
    daiimg::write_png_rgb((FOLDER + "/pic_stripes.png").c_str(), stripes.data(), EDGE * 8, EDGE * 8);
    const Pixels light = baked(graph(image("pic_stripes.png"), R"("base_color": "pic")")).base_color;
    const Pixels data = baked(graph(image("pic_stripes.png", R"(, "kind": "data")"), R"("base_color": "pic")")).base_color;
    CHECK(is(light, 30, 30, 188, 188, 188, 2), "stripes shrink to %d", light[(30 * EDGE + 30) * 4]);
    CHECK(is(data, 30, 30, 128, 128, 128, 2), "stripes of numbers shrink to %d", data[(30 * EDGE + 30) * 4]);
}

void test_a_changed_picture_is_baked() {
    const std::string text = graph(image("pic_changes.png"), R"("base_color": "pic")"), path = FOLDER + "/pic_changes.daitex";
    auto bakes = [&](uint8_t grey) {
        const Pixels px(16 * 16 * 4, grey);
        daiimg::write_png_rgb((FOLDER + "/pic_changes.png").c_str(), px.data(), 16, 16);
        daitex::Graph g;
        std::string err;
        daitex::MapsResult result;
        CHECK(parse(text, &g, &err) && daitex::update_maps(g, path, &result, &err), "%s", err.c_str());
        CHECK(g.files.size() == 1 && g.files[0] == FOLDER + "/pic_changes.png", "the graph hides what it reads");
        return result.baked;
    };
    bakes(10);
    CHECK(bakes(200) && !bakes(200) && bakes(10), "the maps do not follow the picture");
}

void test_missing_pictures_are_named() {
    struct { std::string node; const char *word; } broken[] = {
        { image("nowhere.png"), "nowhere.png" },
        { R"({ "id": "pic", "type": "image" })", "file" },
        { image("test_daitex_pictures"), "test_daitex_pictures" },       // this program
    };
    for (const auto &b : broken) {
        daitex::Graph g;
        std::string err;
        CHECK(!parse(graph(b.node, R"("base_color": "pic")"), &g, &err) && err.find(b.word) != std::string::npos,
              "\"%s\" does not name %s", err.c_str(), b.word);
    }
}

void test_detail_maps() {
    const std::string head = R"("detail": true, "tiling_m": 0.2, "relief_m": 0.002, )";
    const std::string noise = R"({ "id": "n", "type": "noise", "kind": "perlin", "params": { "cells": 8 } },
                                 { "id": "c", "type": "levels", "in": "n", "params": { "out_min": 0.3, "out_max": 0.6 } })";
    const daitex::Bake b = baked(graph(noise, R"("base_color": "c", "height": "n")", head));
    CHECK(b.base_color.empty() && b.normal.empty() && b.detail.size() == (size_t)EDGE * EDGE * 4, "not the detail map alone");
    double mean[3] = {}, spread = 0;
    for (size_t i = 0; i < b.detail.size(); i += 4) {
        for (int c = 0; c < 3; ++c) mean[c] += b.detail[i + c] / (double)(EDGE * EDGE);
        spread = std::max(spread, std::fabs(b.detail[i] - 128.0));
    }
    for (double m : mean) CHECK(std::fabs(m - 128) < 2, "a detail map shifts the surface: %.1f %.1f %.1f", mean[0], mean[1], mean[2]);
    CHECK(spread > 10, "the height does not lean anything");
    const daitex::Bake flat = baked(graph(R"({ "id": "c", "type": "const" })", R"("base_color": "c")", head));
    CHECK(is(flat.detail, 5, 5, 128, 128, 128), "a flat graph changes the surface");

    daitex::Graph g;
    std::string err;
    parse(graph(noise, R"("base_color": "c", "height": "n")", head), &g, &err);
    const std::vector<std::string> paths = daitex::map_paths(g, FOLDER + "/pic_grit.daitex");
    CHECK(paths.size() == 1 && paths[0] == FOLDER + "/pic_grit_detail.png", "the map is called %s", paths[0].c_str());
}

}  // namespace

int main() {
    test_every_kind_of_file();
    test_place_and_alpha();
    test_a_picture_repeats();
    test_colour_is_averaged_as_light();
    test_a_changed_picture_is_baked();
    test_missing_pictures_are_named();
    test_detail_maps();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
