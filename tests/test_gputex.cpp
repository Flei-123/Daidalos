// Textures in the GPU's own formats: block encoders, mips, KTX2, the cache.
// No GPU here; tests/test_texture_memory.cpp lets one read the blocks.
//
//   ./build/test_gputex

#include "bc_decode.hpp"

#include "dai_file.hpp"
#include "dai_parallel.hpp"
#include "gputex/blocks.hpp"
#include "gputex/cache.hpp"
#include "gputex/compress.hpp"
#include "gputex/ktx2.hpp"
#include "gputex/mips.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace {

using gputex::Content;
using gputex::Format;
using gputex::TextureData;

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

struct Block {
    uint8_t px[64];
    template <class Fn> explicit Block(const Fn &colour) {
        for (int i = 0; i < 16; ++i) colour(i % 4, i / 4, px + i * 4);
    }
};

int worst(const uint8_t *a, const uint8_t *b, int count) {
    int most = 0;
    for (int i = 0; i < count; ++i) most = std::max(most, std::abs(a[i] - b[i]));
    return most;
}

void check_bc7(const char *what, const Block &block, int mode, int allowed) {
    uint8_t packed[16], back[64];
    gputex::encode_bc7(block.px, packed);
    CHECK(bcdecode::bc7_mode(packed) == mode, "%s: mode %d", what, bcdecode::bc7_mode(packed));
    CHECK(bcdecode::bc7(packed, back), "%s: not readable", what);
    CHECK(worst(block.px, back, 64) <= allowed, "%s: off by %d", what, worst(block.px, back, 64));
}

void set(uint8_t *p, int r, int g, int b, int a = 255) {
    p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)b; p[3] = (uint8_t)a;
}

void test_bc7() {
    check_bc7("one colour", Block([](int, int, uint8_t *p) { set(p, 37, 201, 90); }), 6, 1);
    check_bc7("black", Block([](int, int, uint8_t *p) { set(p, 0, 0, 0); }), 6, 1);
    check_bc7("white", Block([](int, int, uint8_t *p) { set(p, 255, 255, 255); }), 6, 0);
    check_bc7("a ramp", Block([](int x, int y, uint8_t *p) { const int t = y * 4 + x; set(p, 20 + t * 9, 200 - t * 7, 40 + t * 3); }), 6, 3);
    check_bc7("a ramp backwards", Block([](int x, int y, uint8_t *p) { const int t = 15 - y * 4 - x; set(p, t * 12, t * 9, 0); }), 6, 3);
    check_bc7("alpha", Block([](int x, int, uint8_t *p) { set(p, 90, 120, 60, x * 85); }), 6, 2);
    check_bc7("two ramps side by side", Block([](int x, int y, uint8_t *p) {
        if (x < 2) set(p, 200, 20 + y * 30, 20); else set(p, 10, 40, 220 - y * 30);
    }), 1, 6);
    check_bc7("two ramps on top of each other", Block([](int x, int y, uint8_t *p) {
        if (y < 2) set(p, 30 + x * 40, 90, 20); else set(p, 10, 200 - x * 40, 220);
    }), 1, 6);
}

void test_bc5() {
    const Block block([](int x, int y, uint8_t *p) { set(p, 128 + x * 20 - y * 7, 90 + y * 13, 255); });
    uint8_t packed[16], red[16], green[16];
    gputex::encode_bc5(block.px, packed);
    bcdecode::bc4(packed, red);
    bcdecode::bc4(packed + 8, green);
    int off = 0;
    for (int i = 0; i < 16; ++i)
        off = std::max({ off, std::abs(red[i] - block.px[i * 4]), std::abs(green[i] - block.px[i * 4 + 1]) });
    CHECK(off <= 6, "a tilted normal is off by %d", off);
    const Block flat([](int, int, uint8_t *p) { set(p, 128, 128, 255); });
    gputex::encode_bc5(flat.px, packed);
    bcdecode::bc4(packed, red);
    CHECK(red[0] == 128 && red[15] == 128, "a flat normal leans: %d", red[0]);
}

std::vector<uint8_t> picture(uint32_t w, uint32_t h) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x)
            set(&px[((size_t)y * w + x) * 4], (int)(x * 255 / w), (int)(y * 255 / h), (int)((x ^ y) & 255));
    return px;
}

void test_mips() {
    const uint8_t halves[8] = { 0, 0, 0, 255, 255, 255, 255, 255 };
    CHECK(gputex::build_mips(halves, 2, 1, Content::DATA).level(1)[0] == 128, "data is averaged as numbers");
    const int light = gputex::build_mips(halves, 2, 1, Content::COLOUR).level(1)[0];
    CHECK(light == 188, "half the light of white is stored as %d", light);
    const uint8_t leaning[8] = { 255, 128, 128, 255, 128, 128, 255, 255 };    // +x and +z
    const TextureData normal = gputex::build_mips(leaning, 2, 1, Content::NORMAL);
    const float x = normal.level(1)[0] / 127.5f - 1, z = normal.level(1)[2] / 127.5f - 1;
    CHECK(std::fabs(x - 0.707f) < 0.01f && std::fabs(z - 0.707f) < 0.01f, "the mean direction is %f, %f", x, z);
    const TextureData odd = gputex::build_mips(picture(37, 5).data(), 37, 5, Content::DATA);
    CHECK(odd.levels.size() == 6 && odd.levels[1].w == 18 && odd.levels[1].h == 2 && odd.levels.back().w == 1 &&
          odd.levels.back().h == 1, "37 x 5 has %zu levels", odd.levels.size());
}

void test_compress_whole_pictures() {
    const TextureData rgba = gputex::build_mips(picture(130, 66).data(), 130, 66, Content::COLOUR);
    std::vector<uint8_t> first;
    for (unsigned cores : { 1u, 7u }) {
        daipar::set_workers(cores);
        const TextureData packed = gputex::compress(rgba, Format::BC7);
        CHECK(packed.srgb && packed.levels[0].size == 33 * 17 * 16 && packed.levels.back().size == 16,
              "the levels have the wrong size");
        if (first.empty()) first = packed.bytes;
        CHECK(packed.bytes == first, "the blocks depend on the number of cores");
    }
    daipar::set_workers(0);
}

void test_ktx2() {
    const TextureData rgba = gputex::build_mips(picture(40, 24).data(), 40, 24, Content::COLOUR);
    const TextureData data = gputex::build_mips(picture(40, 24).data(), 40, 24, Content::DATA);
    const TextureData all[] = { rgba, data, gputex::compress(rgba, Format::BC7), gputex::compress(data, Format::BC7),
                                gputex::compress(data, Format::BC5) };
    for (const TextureData &texture : all) {
        const std::vector<uint8_t> file = gputex::write_ktx2(texture);
        TextureData back;
        std::string err;
        CHECK(gputex::read_ktx2(file.data(), file.size(), &back, &err), "%s", err.c_str());
        CHECK(back.format == texture.format && back.srgb == texture.srgb && back.bytes == texture.bytes &&
              back.levels.size() == texture.levels.size(), "a texture came back changed");
        for (size_t cut : { (size_t)0, (size_t)11, (size_t)79, (size_t)100, file.size() - 1 })
            CHECK(!gputex::read_ktx2(file.data(), cut, &back, &err), "read %zu of %zu bytes", cut, file.size());
    }
    std::vector<uint8_t> file = gputex::write_ktx2(rgba);
    TextureData back;
    std::string err;
    file[44] = 2;
    CHECK(!gputex::read_ktx2(file.data(), file.size(), &back, &err) && err.find("supercompressed") != std::string::npos,
          "zstd: %s", err.c_str());
    file[44] = 0;
    file[36] = 6;
    CHECK(!gputex::read_ktx2(file.data(), file.size(), &back, &err) && err.find("cube") != std::string::npos,
          "a cube map: %s", err.c_str());
}

void test_cache() {
    namespace fs = std::filesystem;
    const std::string dir = "build/gputex_cache";
    std::error_code ignored;
    fs::remove_all(dir, ignored);
#ifdef _WIN32
    _putenv_s("DAI_TEXTURE_CACHE", dir.c_str());
#else
    setenv("DAI_TEXTURE_CACHE", dir.c_str(), 1);
#endif
    const uint8_t source[3] = { 1, 2, 3 };
    const std::string key = gputex::cache_key(source, 3, "colour");
    CHECK(key != gputex::cache_key(source, 3, "data") && key != gputex::cache_key(source, 2, "colour"),
          "the key does not tell sources or purposes apart");
    const TextureData made = gputex::compress(gputex::build_mips(picture(64, 64).data(), 64, 64, Content::DATA), Format::BC7);
    TextureData back;
    CHECK(!gputex::cache_load(key, &back), "an empty cache has something");
    gputex::cache_store(key, made);
    CHECK(gputex::cache_load(key, &back) && back.bytes == made.bytes, "the cache lost a texture");
    int files = 0;
    for (const auto &entry : fs::directory_iterator(dir)) files += entry.path().extension() == ".ktx2" ? 1 : 100;
    CHECK(files == 1, "one texture left something else behind (%d)", files);
    FILE *f = daifile::open((dir + "/" + key + ".ktx2").c_str(), "wb");
    std::fputs("broken", f);
    std::fclose(f);
    CHECK(!gputex::cache_load(key, &back), "a broken file was taken for a texture");
    gputex::cache_store(key, made);
    CHECK(gputex::cache_load(key, &back), "a broken file was not replaced");
    fs::remove_all(dir, ignored);
}

}  // namespace

int main() {
    test_bc7();
    test_bc5();
    test_mips();
    test_compress_whole_pictures();
    test_ktx2();
    test_cache();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
