// Textures in the GPU's own formats: block encoders, mips, KTX2, the cache.
// No GPU here; tests/test_texture_memory.cpp lets one read the blocks.
//
//   ./build/test_gputex

#include "dai_file.hpp"
#include "dai_parallel.hpp"
#include "dai_png.hpp"
#include "dai_render.h"
#include "gputex/blocks.hpp"
#include "gputex/cache.hpp"
#include "gputex/compress.hpp"
#include "gputex/ktx2.hpp"
#include "gputex/mips.hpp"
#include "gputex/picture.hpp"
#include "gputex/ready.hpp"
#include "gputex/surface.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <string>
#include <thread>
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

int bc7_mode(const uint8_t *block) {
    int mode = 0;
    while (mode < 8 && !(block[0] >> mode & 1)) ++mode;
    return mode;
}

void check_bc7(const char *what, const Block &block, int mode, int allowed) {
    uint8_t packed[16], back[64];
    gputex::encode_bc7(block.px, packed);
    CHECK(bc7_mode(packed) == mode, "%s: mode %d", what, bc7_mode(packed));
    gputex::decode_bc7(packed, back);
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

// Random blocks in every mode. The number was written down when all 16384 of
// them came out the same, byte for byte, as from Pillow's own BC7 decoder.
void test_bc7_reads_every_mode() {
    const uint64_t AS_PILLOW_READS_THEM = 0xa87aa69b6b8ac8b3ull;
    uint32_t seed = 1;
    uint64_t hash = 1469598103934665603ull;
    for (int b = 0; b < 128 * 128; ++b) {
        uint8_t block[16], rgba[64];
        for (uint8_t &byte : block) {
            seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
            byte = (uint8_t)(seed >> 11);
        }
        const int mode = b % 8;
        block[0] = (uint8_t)((block[0] & ~((2 << mode) - 1)) | 1 << mode);
        gputex::decode_bc7(block, rgba);
        for (uint8_t v : rgba) hash = (hash ^ v) * 1099511628211ull;
    }
    CHECK(hash == AS_PILLOW_READS_THEM, "the blocks read as %016llx", (unsigned long long)hash);
}

void test_bc5() {
    const Block block([](int x, int y, uint8_t *p) { set(p, 128 + x * 20 - y * 7, 90 + y * 13, 255); });
    uint8_t packed[16], back[64];
    gputex::encode_bc5(block.px, packed);
    gputex::decode_bc5(packed, back);
    int off = 0;
    for (int i = 0; i < 16; ++i) off = std::max(off, worst(block.px + i * 4, back + i * 4, 2));
    CHECK(off <= 6, "a tilted normal is off by %d", off);
    const Block flat([](int, int, uint8_t *p) { set(p, 128, 128, 255); });
    gputex::encode_bc5(flat.px, packed);
    gputex::decode_bc5(packed, back);
    CHECK(!worst(flat.px, back, 64), "a flat normal leans: %d, %d, %d", back[0], back[1], back[2]);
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
    const uint8_t thin[8] = { 200, 200, 200, 255, 0, 0, 0, 0 };
    const TextureData covered = gputex::build_mips(thin, 2, 1, Content::COVERED);
    CHECK(covered.level(1)[0] == 200 && covered.level(1)[3] == 128, "what is not there has no colour, but thins the rest");
    const TextureData normal = gputex::build_mips(leaning, 2, 1, Content::NORMAL);
    const float x = normal.level(1)[0] / 127.5f - 1, z = normal.level(1)[2] / 127.5f - 1;
    CHECK(std::fabs(x - 0.707f) < 0.01f && std::fabs(z - 0.707f) < 0.01f, "the mean direction is %f, %f", x, z);
    const TextureData odd = gputex::build_mips(picture(37, 5).data(), 37, 5, Content::DATA);
    CHECK(odd.levels.size() == 6 && odd.levels[1].w == 18 && odd.levels[1].h == 2 && odd.levels.back().w == 1 &&
          odd.levels.back().h == 1, "37 x 5 has %zu levels", odd.levels.size());
}

double solid_share(const TextureData &t, size_t level) {
    size_t solid = 0;
    const size_t bytes = t.levels[level].size;
    for (size_t i = 3; i < bytes; i += 4) solid += t.level(level)[i] >= 128;
    return (double)solid * 4 / (double)bytes;
}

// Needles two pixels wide, more of them to the right.
void test_leaves_keep_their_coverage() {
    std::vector<uint8_t> px((size_t)256 * 256 * 4, 90);
    for (uint32_t y = 0; y < 256; ++y)
        for (uint32_t x = 0; x < 256; ++x) px[((size_t)y * 256 + x) * 4 + 3] = (x * 7 + y * 3) % 32 < 3 + x / 32 ? 255 : 0;
    const TextureData leaves = gputex::build_mips(px.data(), 256, 256, Content::COLOUR);
    for (size_t level = 1; level < 6; ++level)
        CHECK(std::fabs(solid_share(leaves, level) - solid_share(leaves, 0)) < 0.08, "level %zu covers %.2f instead of %.2f", level,
              solid_share(leaves, level), solid_share(leaves, 0));
    for (size_t level = 6; level < 9; ++level)
        CHECK(solid_share(leaves, level) > 0, "level %zu is bald, a far tree vanishes", level);
    for (uint32_t i = 0; i < 256 * 256; ++i) px[(size_t)i * 4 + 3] = i % 256 < 128 && i / 256 < 128 ? 255 : 0;
    CHECK(gputex::build_mips(px.data(), 256, 256, Content::COLOUR).level(2)[3] == 255, "a fully covered pixel lost some of it");
    for (size_t i = 3; i < px.size(); i += 4) px[i] = (uint8_t)(i / 4 % 256);
    const TextureData glow = gputex::build_mips(px.data(), 256, 256, Content::COLOUR);
    CHECK(glow.level(8)[3] >= 126 && glow.level(8)[3] <= 129, "a soft alpha is only averaged, got %d", glow.level(8)[3]);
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

// The three kinds of file are one kind of picture.
void test_pictures() {
    const uint32_t w = 38, h = 21;                 // blocks hang over the edge
    const std::vector<uint8_t> px = picture(w, h);
    const TextureData rgba = gputex::build_mips(px.data(), w, h, Content::DATA);
    struct { const char *what; std::vector<uint8_t> file; int allowed; } files[] = {
        { "PNG", daiimg::encode_png_rgb(px.data(), w, h), 0 },
        { "KTX2, plain", gputex::write_ktx2(rgba), 0 },
        { "KTX2, BC7", gputex::write_ktx2(gputex::compress(rgba, Format::BC7)), 40 },
    };
    for (const auto &f : files) {
        gputex::Picture back;
        std::string err;
        CHECK(gputex::read_picture(f.file.data(), f.file.size(), &back, &err), "%s: %s", f.what, err.c_str());
        CHECK(back.w == w && back.h == h && back.rgba.size() == px.size() &&
              worst(px.data(), back.rgba.data(), (int)px.size()) <= f.allowed, "%s: another picture", f.what);
    }
    gputex::Picture none;
    std::string err;
    CHECK(!gputex::read_picture(px.data(), 40, &none, &err) && !err.empty(), "bytes that are no picture were read");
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

/* Several threads want the same picture and another one: each is made once, and
 * is what the upload would have made itself. */
void test_ready_ahead() {
    namespace fs = std::filesystem;
    const std::string dir = "build/gputex_cache";       // named by test_cache
    std::vector<std::vector<uint8_t>> files;
    for (uint32_t i = 0; i < 2; ++i) files.push_back(daiimg::encode_png_rgb(picture(128, 128 << i).data(), 128, 128 << i));
    daipar::set_workers(8);
    daipar::for_rows(16, [&](int i) { gputex::make_ready(files[i % 2].data(), files[i % 2].size(), DAI_TEXTURE_DATA_MAP); }, 1);
    daipar::set_workers(0);
    for (uint32_t i = 0; i < 2; ++i) {
        const gputex::Purpose &purpose = gputex::purpose_of(DAI_TEXTURE_DATA_MAP);
        const std::string key = gputex::cache_key(files[i].data(), files[i].size(), purpose.name);
        TextureData ready;
        CHECK(gputex::cache_has(key) && gputex::cache_load(key, &ready), "picture %u is not ready", i);
        const TextureData made = gputex::make_surface(picture(128, 128 << i).data(), 128, 128 << i, purpose, "");
        CHECK(ready.bytes == gputex::compress(made, Format::BC7).bytes, "picture %u became something else ahead of time", i);
    }
    int count = 0;
    for (const auto &entry : fs::directory_iterator(dir)) count += entry.path().extension() == ".ktx2" ? 1 : 100;
    CHECK(count == 2, "two pictures left %d files", count);
    gputex::make_ready(files[0].data(), files[0].size(), DAI_TEXTURE_PICTURE);
    CHECK(!gputex::cache_has(gputex::cache_key(files[0].data(), files[0].size(), "picture")), "a picture of the menus was compressed");
    std::error_code ignored;
    fs::remove_all(dir, ignored);
}

/* What a scene needs next waits in memory, each once, and is the same as from disk. */
void test_ready_in_memory() {
    namespace fs = std::filesystem;
    const std::vector<uint8_t> file = daiimg::encode_png_rgb(picture(128, 128).data(), 128, 128);
    const std::string key = gputex::cache_key(file.data(), file.size(), gputex::purpose_of(DAI_TEXTURE_DATA_MAP).name);
    TextureData made, loaded, none;
    gputex::make_ready_now(file.data(), file.size(), DAI_TEXTURE_DATA_MAP);
    CHECK(gputex::ready_take(key, &made) && !gputex::ready_take(key, &none), "it does not wait there once");
    gputex::make_ready_now(file.data(), file.size(), DAI_TEXTURE_DATA_MAP);
    CHECK(gputex::ready_take(key, &loaded) && loaded.bytes == made.bytes, "from disk it is another one");
    gputex::make_ready_now(file.data(), file.size(), DAI_TEXTURE_DATA_MAP);
    gputex::ready_clear();
    CHECK(!gputex::ready_take(key, &none), "what nobody took stays for ever");
    std::error_code ignored;
    fs::remove_all("build/gputex_cache", ignored);
}

/* Read eight bytes at a time: every one of them counts, also behind the last eight. */
void test_key_tells_bytes_apart() {
    std::vector<uint8_t> source(27, 7);
    std::set<std::string> keys = { gputex::cache_key(source.data(), source.size(), "colour") };
    for (size_t i = 0; i < source.size(); ++i)
        for (uint8_t bit = 1; bit; bit = (uint8_t)(bit << 1)) {
            source[i] ^= bit;
            keys.insert(gputex::cache_key(source.data(), source.size(), "colour"));
            source[i] ^= bit;
        }
    CHECK(keys.size() == 1 + source.size() * 8, "%zu keys for %zu sources", keys.size(), 1 + source.size() * 8);
}

/* Work inside work stays on its thread, and afterwards all cores are back. */
void test_rows_within_rows() {
    std::vector<int> threads(64, 0);
    daipar::set_workers(4);
    daipar::for_rows(8, [&](int y) {
        const std::thread::id outer = std::this_thread::get_id();
        daipar::for_rows(8, [&](int x) { threads[(size_t)(y * 8 + x)] = std::this_thread::get_id() == outer; }, 1);
    }, 1);
    daipar::set_workers(0);
    CHECK(std::count(threads.begin(), threads.end(), 1) == 64, "rows within rows went to other threads");
    CHECK(!daipar::alone(), "the caller was left alone");
}

}  // namespace

int main() {
    test_bc7();
    test_bc7_reads_every_mode();
    test_bc5();
    test_mips();
    test_leaves_keep_their_coverage();
    test_compress_whole_pictures();
    test_ktx2();
    test_pictures();
    test_cache();
    test_ready_ahead();
    test_ready_in_memory();
    test_key_tells_bytes_apart();
    test_rows_within_rows();
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
