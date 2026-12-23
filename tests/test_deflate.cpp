// The compressor behind every PNG the engine writes, against its own reader.
// tests/test_agent.py reads the same files with Python's zlib.
//
//   ./build/test_deflate [outdir]       # outdir defaults to /tmp

#include "dai_deflate.hpp"
#include "dai_parallel.hpp"
#include "dai_png.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

using Bytes = std::vector<uint8_t>;

const size_t BLOCK = 128 * 1024;      // the encoder's block, whose borders are worth a look

struct Random {
    uint32_t state = 12345;
    uint32_t next() { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }
};

Bytes noise(size_t size) {
    Random random;
    Bytes out(size);
    for (uint8_t &b : out) b = (uint8_t)(random.next() >> 11);
    return out;
}

// Few bits per byte, like a filtered row of a texture.
Bytes small_steps(size_t size) {
    Random random;
    Bytes out(size);
    for (uint8_t &b : out) b = (uint8_t)((random.next() & 7) + (random.next() & 7) - 7);
    return out;
}

Bytes phrases(size_t size) {
    const std::string words[4] = { "scale ", "moss and bark ", "a needle, ", "rust " };
    Random random;
    Bytes out;
    while (out.size() < size) {
        const std::string &w = words[random.next() & 3];
        out.insert(out.end(), w.begin(), w.end());
    }
    out.resize(size);
    return out;
}

// Every value twice as frequent as the one before: a tree deeper than the 15
// bits deflate allows.
Bytes steep_counts() {
    Bytes out;
    for (int value = 0; value < 20; ++value) out.insert(out.end(), (size_t)1 << value, (uint8_t)(value * 11));
    Random random;
    for (size_t i = out.size() - 1; i > 0; --i) std::swap(out[i], out[random.next() % (i + 1)]);
    out.resize(BLOCK - 1);
    return out;
}

size_t packed_size(const Bytes &data, const char *what) {
    const Bytes packed = daiimg::zlib_compress(data.data(), data.size());
    Bytes back;
    CHECK(daiimg::inflate_zlib(packed.data(), packed.size(), back) && back == data,
          "%s, %zu bytes: %zu came back", what, data.size(), back.size());
    return packed.size();
}

void test_round_trips() {
    const size_t sizes[] = { 0, 1, 2, 3, 4, 300, BLOCK - 1, BLOCK, BLOCK + 1, 3 * BLOCK + 777 };
    for (size_t size : sizes) {
        packed_size(Bytes(size, 0), "zeroes");
        packed_size(noise(size), "noise");
        packed_size(small_steps(size), "small steps");
        packed_size(phrases(size), "phrases");
    }
    packed_size(steep_counts(), "steep counts");
}

void test_sizes() {
    const size_t size = 4 * BLOCK;
    CHECK(packed_size(Bytes(size, 7), "one value") < size / 200, "a single value does not pack");
    CHECK(packed_size(noise(size), "noise") < size + 200, "noise grows");
    CHECK(packed_size(small_steps(size), "small steps") < size * 6 / 10, "small steps keep more than 60 %%");
    CHECK(packed_size(phrases(size), "phrases") < size / 4, "text keeps more than a quarter");
}

void test_the_same_bytes_from_any_number_of_cores() {
    const Bytes data = phrases(9 * BLOCK + 5);
    Bytes packed[3];
    const unsigned cores[3] = { 1, 3, 16 };
    for (int i = 0; i < 3; ++i) {
        daipar::set_workers(cores[i]);
        packed[i] = daiimg::zlib_compress(data.data(), data.size());
    }
    daipar::set_workers(0);
    CHECK(packed[0] == packed[1] && packed[0] == packed[2], "the stream depends on the number of cores");
}

void test_png(const std::string &dir) {
    const uint32_t w = 301, h = 97;
    Bytes rgba((size_t)w * h * 4);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t *p = &rgba[((size_t)y * w + x) * 4];
            p[0] = (uint8_t)x; p[1] = (uint8_t)(y * 2); p[2] = (uint8_t)(x * y); p[3] = 255;
        }
    const std::string path = dir + "/deflate_note.png";
    const daiimg::PngText note = { "maker", "a note of our own" };
    CHECK(daiimg::write_png_rgb(path.c_str(), rgba.data(), w, h, &note), "cannot write %s", path.c_str());
    CHECK(daiimg::read_png_text(path.c_str(), "maker") == note.value, "the note is lost");
    CHECK(daiimg::read_png_text(path.c_str(), "make").empty() && daiimg::read_png_text("nowhere.png", "maker").empty(),
          "a note nobody wrote");
    Bytes back;
    uint32_t bw = 0, bh = 0;
    char err[256] = { 0 };
    CHECK(daiimg::read_png_file(path.c_str(), back, &bw, &bh, err, sizeof(err)) && bw == w && bh == h && back == rgba,
          "the picture came back changed: %s", err);
    std::remove(path.c_str());
}

}  // namespace

int main(int argc, char **argv) {
    test_round_trips();
    test_sizes();
    test_the_same_bytes_from_any_number_of_cores();
    test_png(argc > 1 ? argv[1] : "/tmp");
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
