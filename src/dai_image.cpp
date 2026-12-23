// Image output: PNG and PPM. No zlib and no third party header; the compressor
// is src/dai_deflate.cpp, the reader src/dai_inflate.cpp.
//
// Compressed because this repository keeps its evidence pictures in git, and
// because every baked texture map is one of these files. The row filters do most
// of the work on a render: a panel of one colour becomes a row of zeroes.

#include "dai_deflate.hpp"
#include "dai_parallel.hpp"
#include "dai_png.hpp"

#include <array>
#include <cstdio>
#include <cstring>

namespace daiimg {

namespace {

const uint8_t SIGNATURE[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
const size_t MAX_TEXT = 4096;

std::array<uint32_t, 256> make_crc_table() {
    std::array<uint32_t, 256> table;
    for (uint32_t n = 0; n < 256; ++n) {
        uint32_t c = n;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        table[n] = c;
    }
    return table;
}

uint32_t crc32_buf(const uint8_t *d, size_t n) {
    static const std::array<uint32_t, 256> table = make_crc_table();
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void be32(std::vector<uint8_t> &v, uint32_t x) {
    for (int shift = 24; shift >= 0; shift -= 8) v.push_back((uint8_t)(x >> shift));
}

uint32_t be32_at(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

void chunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data) {
    be32(out, (uint32_t)data.size());
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, crc32_buf(out.data() + start, out.size() - start));
}

uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    const int p = (int)a + b - c;
    const int pa = p > a ? p - a : a - p, pb = p > b ? p - b : b - p, pc = p > c ? p - c : c - p;
    if (pa <= pb && pa <= pc) return a;
    return pb <= pc ? b : c;
}

uint8_t predicted(int filter, uint8_t left, uint8_t above, uint8_t corner) {
    switch (filter) {
        case 1: return left;
        case 2: return above;
        case 3: return (uint8_t)(((int)left + above) >> 1);
        case 4: return paeth(left, above, corner);
        default: return 0;
    }
}

/* One scanline under each of the five filters; the one with the smallest sum of
 * absolute differences is written, as the PNG specification suggests. */
void filter_row(const uint8_t *row, const uint8_t *above, size_t stride, uint8_t *out) {
    std::vector<uint8_t> line(stride);
    uint32_t best = 0xFFFFFFFFu;
    for (int filter = 0; filter < 5; ++filter) {
        uint32_t score = 0;
        for (size_t k = 0; k < stride; ++k) {
            const uint8_t left = k >= 3 ? row[k - 3] : 0, corner = k >= 3 ? above[k - 3] : 0;
            const uint8_t v = (uint8_t)(row[k] - predicted(filter, left, above[k], corner));
            line[k] = v;
            score += v < 128 ? v : 256u - v;
        }
        if (score >= best) continue;
        best = score;
        out[0] = (uint8_t)filter;
        std::memcpy(out + 1, line.data(), stride);
    }
}

std::vector<uint8_t> filtered_rows(const uint8_t *rgba, uint32_t w, uint32_t h) {
    const size_t stride = (size_t)w * 3;
    /* a row of zeroes first: what lies above the top row */
    std::vector<uint8_t> rgb(stride * ((size_t)h + 1), 0), raw((stride + 1) * h);
    daipar::for_rows((int)h, [&](int y) {
        const uint8_t *from = rgba + (size_t)y * w * 4;
        uint8_t *to = &rgb[stride * ((size_t)y + 1)];
        for (uint32_t x = 0; x < w; ++x) std::memcpy(to + x * 3, from + x * 4, 3);
    }, 64);
    daipar::for_rows((int)h, [&](int y) {
        filter_row(&rgb[stride * ((size_t)y + 1)], &rgb[stride * (size_t)y], stride, &raw[(stride + 1) * (size_t)y]);
    });
    return raw;
}

std::vector<uint8_t> text_data(const PngText &text) {
    std::vector<uint8_t> data(text.key.begin(), text.key.end());
    data.push_back(0);
    data.insert(data.end(), text.value.begin(), text.value.end());
    return data;
}

} // namespace

std::vector<uint8_t> encode_png_rgb(const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text) {
    std::vector<uint8_t> png(SIGNATURE, SIGNATURE + 8), header;
    be32(header, w);
    be32(header, h);
    for (uint8_t v : { 8, 2, 0, 0, 0 }) header.push_back(v);   /* 8 bit, RGB, deflate, filtered, plain */
    chunk(png, "IHDR", header);
    if (text) chunk(png, "tEXt", text_data(*text));
    const std::vector<uint8_t> raw = filtered_rows(rgba, w, h);
    chunk(png, "IDAT", zlib_compress(raw.data(), raw.size()));
    chunk(png, "IEND", {});
    return png;
}

bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h, const PngText *text) {
    const std::vector<uint8_t> png = encode_png_rgb(rgba, w, h, text);
    FILE *f = std::fopen(path, "wb");
    if (!f) return false;
    const bool written = std::fwrite(png.data(), 1, png.size(), f) == png.size();
    return std::fclose(f) == 0 && written;
}

std::string read_png_text(const char *path, const std::string &key) {
    std::string found;
    FILE *f = std::fopen(path, "rb");
    if (!f) return found;
    uint8_t head[8];
    bool reading = std::fread(head, 1, 8, f) == 8 && !std::memcmp(head, SIGNATURE, 8);
    while (reading && found.empty() && std::fread(head, 1, 8, f) == 8 && std::memcmp(head + 4, "IDAT", 4)) {
        const uint32_t size = be32_at(head);
        if (std::memcmp(head + 4, "tEXt", 4) || size > MAX_TEXT) {
            reading = std::fseek(f, (long)size + 4, SEEK_CUR) == 0;
            continue;
        }
        std::string data(size + 4, '\0');                      /* with its checksum */
        reading = std::fread(&data[0], 1, data.size(), f) == data.size();
        if (reading && data.compare(0, key.size() + 1, key + '\0') == 0)
            found = data.substr(key.size() + 1, size - key.size() - 1);
    }
    std::fclose(f);
    return found;
}

bool write_ppm_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h) {
    FILE *f = std::fopen(path, "wb");
    if (!f) return false;
    std::fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (size_t i = 0; i < (size_t)w * h * 4; i += 4) std::fwrite(&rgba[i], 1, 3, f);
    std::fclose(f);
    return true;
}

} // namespace daiimg
