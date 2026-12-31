// PNG reader (RFC 2083); the packed bytes go through src/dai_inflate.cpp.
//
// Supported PNG subset: 8 and 16 bit, greyscale / GA / RGB / RGBA / palette,
// plain or Adam7 interlaced. That covers everything Blender, Krita, GIMP and
// any texture pipeline will hand you. 16 bit is downsampled to 8.
//
// read_png() also answers for JPEG. Every caller in the engine asks it "turn
// these bytes into pixels", and having each of them sniff the first three
// bytes for themselves is how one of them ends up not doing it. The JPEG
// decoder itself lives in src/dai_jpeg.cpp.

#include "dai_crc32.hpp"
#include "dai_file.hpp"
#include "dai_png.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#ifdef __SSE2__
#include <emmintrin.h>
#endif

namespace daiimg {

namespace {

uint32_t be32_at(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// Does a chunk header start here, and does it look like one? A type is four
// letters; a length past the end of the file is not a length.
bool looks_like_chunk(const uint8_t *file, size_t size, size_t at) {
    if (at + 8 > size) return false;
    for (int i = 0; i < 4; ++i) {
        uint8_t c = file[at + 4 + i];
        bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
        if (!letter) return false;
    }
    uint32_t len = ((uint32_t)file[at] << 24) | ((uint32_t)file[at + 1] << 16) |
                   ((uint32_t)file[at + 2] << 8) | file[at + 3];
    return (size_t)len + 12 + at <= size + 12;
}

int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return a;
    return (pb <= pc) ? b : c;
}

#ifdef __SSE2__
__m128i pick(__m128i mask, __m128i yes, __m128i no) { return _mm_or_si128(_mm_and_si128(mask, yes), _mm_andnot_si128(mask, no)); }
__m128i size_of(__m128i v) { return _mm_max_epi16(v, _mm_sub_epi16(_mm_setzero_si128(), v)); }

// A whole pixel of 3 or 4 bytes at a time: which neighbour is nearest is a coin
// toss for every byte, and guessing branches wrong costs more than the sums.
// Returns how far it came; the last bytes of a row are too few to read as four.
size_t unfilter_paeth(const uint8_t *src, const uint8_t *above, size_t bytes, size_t bpp, uint8_t *row) {
    const __m128i zero = _mm_setzero_si128();
    const auto load = [&](const uint8_t *from) {
        int four;
        std::memcpy(&four, from, 4);
        return _mm_unpacklo_epi8(_mm_cvtsi32_si128(four), zero);
    };
    __m128i a = zero, c = zero;
    size_t x = 0;
    for (; x + 4 <= bytes; x += bpp) {
        const __m128i b = load(above + x);
        const __m128i to_a = _mm_sub_epi16(b, c), to_b = _mm_sub_epi16(a, c);      // the guess a + b - c, seen from a and b
        const __m128i pa = size_of(to_a), pb = size_of(to_b), pc = size_of(_mm_add_epi16(to_a, to_b));
        const __m128i least = _mm_min_epi16(pc, _mm_min_epi16(pa, pb));
        const __m128i nearest = pick(_mm_cmpeq_epi16(least, pa), a, pick(_mm_cmpeq_epi16(least, pb), b, c));
        a = _mm_and_si128(_mm_add_epi16(load(src + x), nearest), _mm_set1_epi16(255));
        c = b;
        const int four = _mm_cvtsi128_si32(_mm_packus_epi16(a, a));
        std::memcpy(row + x, &four, bpp);
    }
    return x;
}
#else
size_t unfilter_paeth(const uint8_t *, const uint8_t *, size_t, size_t, uint8_t *) { return 0; }
#endif

// One row's filter undone. `above` is a row of zeroes for the first one, `bpp`
// the bytes to the same sample of the pixel on the left. `row` may lie over
// `src` as long as it starts before it.
void unfilter_row(int filter, const uint8_t *src, const uint8_t *above, size_t bytes, size_t bpp, uint8_t *row) {
    const size_t edge = bytes < bpp ? bytes : bpp;      // has no pixel on its left
    switch (filter) {
    case 1:
        std::memmove(row, src, edge);
        for (size_t x = edge; x < bytes; ++x) row[x] = (uint8_t)(src[x] + row[x - bpp]);
        return;
    case 2:
        for (size_t x = 0; x < bytes; ++x) row[x] = (uint8_t)(src[x] + above[x]);
        return;
    case 3:
        for (size_t x = 0; x < edge; ++x) row[x] = (uint8_t)(src[x] + above[x] / 2);
        for (size_t x = edge; x < bytes; ++x) row[x] = (uint8_t)(src[x] + (row[x - bpp] + above[x]) / 2);
        return;
    case 4:
        for (size_t x = bpp == 3 || bpp == 4 ? unfilter_paeth(src, above, bytes, bpp, row) : 0; x < bytes; ++x)
            row[x] = (uint8_t)(src[x] + (x < bpp ? above[x] : paeth(row[x - bpp], above[x], above[x - bpp])));
        return;
    default:
        std::memmove(row, src, bytes);
    }
}

// The samples of a PNG as the file has them, filters undone.
struct PngRows {
    uint32_t w = 0, h = 0;
    int depth = 0, color = 0, channels = 0;
    size_t stride = 0;
    std::vector<uint8_t> img, palette, trns;
    bool whole = true;              // its checksum arrived
    uint32_t short_by = 0;          // rows the file did not contain
    uint32_t bad_rows = 0;          // rows whose filter byte was impossible
};

// Returns false on anything it does not support, and says why in `err`.
bool decode_png(const uint8_t *file, size_t size, PngRows *rows, char *err, size_t err_len) {
    auto fail = [&](const char *m) { if (err && err_len) std::snprintf(err, err_len, "%s", m); return false; };
    static const uint8_t SIG[8] = { 0x89,'P','N','G',0x0D,0x0A,0x1A,0x0A };
    if (size < 8 || std::memcmp(file, SIG, 8) != 0) return fail("not a PNG file");

    uint32_t &w = rows->w, &h = rows->h;
    int &depth = rows->depth, &color = rows->color, interlace = 0;
    std::vector<uint8_t> idat, &palette = rows->palette, &trns = rows->trns;
    size_t pos = 8;
    while (pos + 8 <= size) {
        uint32_t len = be32_at(file + pos);
        const char *type = (const char *)file + pos + 4;
        const uint8_t *data = file + pos + 8;
        if (pos + 12 + len > size) {
            // The file ends inside a chunk. Hard-failing here threw away a
            // picture that was perfectly readable: writers append things, a
            // copy can lose its last bytes, and the ONLY chunks that matter
            // have usually arrived long before. If the header and some pixel
            // data are already in hand, decode what there is; complain only
            // when there is nothing to decode.
            if (w && h && !idat.empty()) break;
            char m[128];
            std::snprintf(m, sizeof(m),
                          "file ends inside a '%c%c%c%c' chunk: it wants %u more bytes",
                          type[0], type[1], type[2], type[3],
                          (unsigned)(pos + 12 + len - size));
            return fail(m);
        }
        if (!std::memcmp(type, "IHDR", 4)) {
            if (len < 13) return fail("bad IHDR");
            w = be32_at(data); h = be32_at(data + 4);
            depth = data[8]; color = data[9]; interlace = data[12];
        } else if (!std::memcmp(type, "PLTE", 4)) {
            palette.assign(data, data + len);
        } else if (!std::memcmp(type, "tRNS", 4)) {
            trns.assign(data, data + len);
        } else if (!std::memcmp(type, "IDAT", 4)) {
            uint32_t stored = be32_at(data + len);
            // Asks the chunk whether it is telling the truth about its own length.
            // It is not paranoia: the file that started all this declares an IDAT
            // 66 bytes shorter than the one it actually contains, and believing
            // the number threw away the end of the picture.
            uint32_t want = dai_crc32(file + pos + 4, len + 4);
            uint32_t use = len;
            if (stored != want) {
                // The chunk is lying about itself. Rather than trust it or
                // give up, find where the NEXT chunk really starts and take
                // everything up to it: a writer that got the length wrong
                // still wrote the bytes, and those bytes are the picture.
                //
                // Windows opens this file. So should this decoder - being
                // stricter than every other reader on the machine is not
                // correctness, it is a bug with a rulebook.
                for (size_t q = pos + 8; q + 12 <= size; ++q) {
                    if (!looks_like_chunk(file, size, q)) continue;
                    const char *t2 = (const char *)file + q + 4;
                    if (std::memcmp(t2, "IEND", 4) && std::memcmp(t2, "IDAT", 4)) continue;
                    uint32_t l2 = be32_at(file + q);
                    if (dai_crc32(file + q + 4, l2 + 4) != be32_at(file + q + 8 + l2)) continue;
                    size_t end = q - 4;                     // its own CRC sits here
                    if (end > pos + 8 && end - (pos + 8) <= size) use = (uint32_t)(end - (pos + 8));
                    break;
                }
                if (use < len) use = len;                   // never shrink below the claim
            }
            if (pos + 8 + use > size) use = (uint32_t)(size - pos - 8);
            idat.insert(idat.end(), data, data + use);
            if (use != len) { pos += 12 + use; continue; }  // walk on from the REAL end
        } else if (!std::memcmp(type, "IEND", 4)) {
            break;
        }
        pos += 12 + len;
    }
    if (!w || !h) return fail("no IHDR");
    if (interlace != 0 && interlace != 1) return fail("unknown PNG interlace method");
    if (depth != 8 && depth != 16 && !(color == 3 && (depth == 1 || depth == 2 || depth == 4)))
        return fail("unsupported bit depth");

    int &channels = rows->channels;
    switch (color) {
    case 0: channels = 1; break;   // grey
    case 2: channels = 3; break;   // rgb
    case 3: channels = 1; break;   // palette index
    case 4: channels = 2; break;   // grey + alpha
    case 6: channels = 4; break;   // rgba
    default: return fail("unsupported colour type");
    }

    std::vector<uint8_t> raw;
    raw.reserve((size_t)w * h * channels * (depth == 16 ? 2 : 1) + h + INFLATE_ROOM);
    if (idat.empty()) return fail("no IDAT data");
    bool &whole = rows->whole;
    whole = inflate_zlib(idat.data(), idat.size(), raw);
    if (!whole && raw.empty())
        return fail("inflate failed (compressed image data could not be unpacked)");

    int bits_per_pixel = channels * depth;
    const size_t stride = rows->stride = ((size_t)w * bits_per_pixel + 7) / 8;
    int filter_bpp = (bits_per_pixel + 7) / 8;

    const size_t arrived = raw.size();
    raw.resize(std::max(arrived, stride * h));
    const uint8_t *src = raw.data();
    size_t left = arrived;
    uint32_t &short_by = rows->short_by, &bad_rows = rows->bad_rows;

    // Undoes the per scanline filters of ONE rectangle of pixels. A plain PNG
    // is one of these that happens to be the whole image; an interlaced one is
    // seven of them, each a smaller picture in its own right. Writing it once
    // is the only reason Adam7 costs a dozen lines instead of a second decoder.
    auto unfilter = [&](uint32_t pw, uint32_t ph, uint8_t *out) {
        size_t ps = ((size_t)pw * bits_per_pixel + 7) / 8;
        if (!pw || !ph) return;
        // A truncated file gets the rows it has. Refusing the whole picture
        // over a missing tail is how a logo that was 99% there showed up as a
        // red cross - and the cross says nothing about which bytes were lost.
        uint32_t have = (ps + 1) ? (uint32_t)(left / (ps + 1)) : 0;
        const size_t missing = have < ph ? ph - have : 0, end = ps * ph;
        short_by += (uint32_t)missing;
        ph -= (uint32_t)missing;
        const std::vector<uint8_t> blank(ps, 0);
        for (uint32_t y = 0; y < ph; ++y) {
            // An impossible filter byte. Every other reader on the machine -
            // Windows Photos included - treats it as "no filter" and keeps
            // going, and what comes out is a picture with a scar rather than no
            // picture at all. Counted, so the Console can say how much of it is
            // suspect.
            const int f = *src++; --left;
            if (f > 4) ++bad_rows;
            uint8_t *cur = out + (size_t)y * ps;
            unfilter_row(f, src, y ? cur - ps : blank.data(), ps, (size_t)filter_bpp, cur);
            src += ps; left -= ps;
        }
        std::memset(out + end - missing * ps, 0, missing * ps);
    };

    if (!interlace) {
        // Where they are: a filtered row is a byte longer than a plain one.
        unfilter(w, h, raw.data());
        raw.resize(stride * h);
        rows->img.swap(raw);
    } else {
        // Adam7. Seven passes, each picking a coarser or finer lattice of the
        // same picture, so a half loaded file already shows something. Nothing
        // about DECODING changes - the pixels simply land somewhere other than
        // next to each other, which is the whole of the work below.
        // Zeroed, because a pass that is empty on a narrow image must leave
        // black rather than rubbish.
        std::vector<uint8_t> &img = rows->img;
        img.assign(stride * h, 0);
        static const uint32_t XO[7] = { 0, 4, 0, 2, 0, 1, 0 };
        static const uint32_t YO[7] = { 0, 0, 4, 0, 2, 0, 1 };
        static const uint32_t XS[7] = { 8, 8, 4, 4, 2, 2, 1 };
        static const uint32_t YS[7] = { 8, 8, 8, 4, 4, 2, 2 };
        for (int pi = 0; pi < 7; ++pi) {
            uint32_t pw = w > XO[pi] ? (w - XO[pi] + XS[pi] - 1) / XS[pi] : 0;
            uint32_t ph = h > YO[pi] ? (h - YO[pi] + YS[pi] - 1) / YS[pi] : 0;
            if (!pw || !ph) continue;          // a pass can be empty on a small image
            size_t ps = ((size_t)pw * bits_per_pixel + 7) / 8;
            std::vector<uint8_t> pass(ps * ph);
            unfilter(pw, ph, pass.data());
            for (uint32_t py = 0; py < ph; ++py) {
                const uint8_t *prow = &pass[(size_t)py * ps];
                uint8_t *drow = &img[(size_t)(YO[pi] + py * YS[pi]) * stride];
                for (uint32_t px = 0; px < pw; ++px) {
                    uint32_t dx = XO[pi] + px * XS[pi];
                    if (bits_per_pixel >= 8) {
                        size_t n = (size_t)bits_per_pixel / 8;
                        std::memcpy(drow + (size_t)dx * n, prow + (size_t)px * n, n);
                    } else {
                        // 1, 2 and 4 bit palette entries: the destination byte
                        // holds several pixels, so this is a read and a merge,
                        // not a copy.
                        int per = 8 / bits_per_pixel;
                        unsigned mask = (1u << bits_per_pixel) - 1u;
                        int ss = 8 - bits_per_pixel * (int)(px % (uint32_t)per) - bits_per_pixel;
                        unsigned v = ((unsigned)prow[px / (uint32_t)per] >> ss) & mask;
                        int ds = 8 - bits_per_pixel * (int)(dx % (uint32_t)per) - bits_per_pixel;
                        uint8_t &dst = drow[dx / (uint32_t)per];
                        dst = (uint8_t)((dst & ~(mask << ds)) | (v << ds));
                    }
                }
            }
        }
    }

    return true;
}

// A file that ends in the middle is a file somebody should know about - a
// download that stopped, a disk that filled up - so the reason travels back in
// `err` even on the way out of a successful call.
void report_damage(const PngRows &rows, char *err, size_t err_len) {
    if (!err || !err_len || (rows.whole && !rows.short_by && !rows.bad_rows)) return;
    if (rows.bad_rows)
        std::snprintf(err, err_len,
                      "the file is damaged: %u of %u rows had to be guessed at, so the "
                      "picture is shown but parts of it will look wrong",
                      rows.bad_rows, rows.h);
    else if (rows.short_by)
        std::snprintf(err, err_len, "the file ends early: %u of %u rows arrived, the rest is blank",
                      rows.h - rows.short_by, rows.h);
    else
        std::snprintf(err, err_len, "the file ends without its checksum - every row arrived, so it was decoded anyway");
}

uint32_t palette_index(const PngRows &p, const uint8_t *row, uint32_t x) {
    if (p.depth == 8) return row[x];
    const int per = 8 / p.depth, shift = 8 - p.depth * (int)(x % per) - p.depth;
    return (row[x / per] >> shift) & ((1 << p.depth) - 1);
}

} // namespace

// Decodes a PNG file into tightly packed RGBA8.
bool read_png(const uint8_t *file, size_t size, std::vector<uint8_t> &rgba,
              uint32_t *out_w, uint32_t *out_h, char *err, size_t err_len) {
    // A JPEG is not a PNG, but it IS a picture, and the caller wanted pixels.
    if (size >= 3 && file[0] == 0xFF && file[1] == 0xD8 && file[2] == 0xFF)
        return read_jpeg(file, size, rgba, out_w, out_h, err, err_len);
    PngRows p;
    if (!decode_png(file, size, &p, err, err_len)) return false;
    if (p.color == 3 && p.palette.empty()) {
        if (err && err_len) std::snprintf(err, err_len, "paletted PNG with no PLTE chunk");
        return false;
    }
    rgba.assign((size_t)p.w * p.h * 4, 255);
    bool unknown_color = false;
    const int step = p.depth / 8;       // 1 or 2 bytes per sample; of two the high one
    for (uint32_t y = 0; y < p.h; ++y) {
        const uint8_t *row = &p.img[(size_t)y * p.stride];
        if (p.color == 2 && p.depth == 8) {         // nearly every texture is one of these
            uint8_t *o = &rgba[(size_t)y * p.w * 4];
            for (uint32_t x = 0; x < p.w; ++x) for (int c = 0; c < 3; ++c) o[x * 4 + c] = row[x * 3 + c];
            continue;
        }
        for (uint32_t x = 0; x < p.w; ++x) {
            uint8_t *o = &rgba[((size_t)y * p.w + x) * 4];
            if (p.color == 3) {
                // An index past the end of the palette can only come from
                // bytes that are not picture data any more. Refusing the whole
                // file over one is how a damaged logo became a red cross;
                // clamping it paints that pixel the first colour and lets the
                // rest of the image through, which is what every other reader
                // does.
                uint32_t index = palette_index(p, row, x);
                if (index * 3 + 2 >= p.palette.size()) { index = 0; unknown_color = true; }
                std::memcpy(o, &p.palette[index * 3], 3);
                o[3] = index < p.trns.size() ? p.trns[index] : 255;
                continue;
            }
            const uint8_t *s = row + (size_t)x * p.channels * step;
            const bool grey = p.color == 0 || p.color == 4;
            o[0] = s[0];
            o[1] = grey ? s[0] : s[step];
            o[2] = grey ? s[0] : s[2 * step];
            if (p.color == 4) o[3] = s[step];
            if (p.color == 6) o[3] = s[3 * step];
        }
    }
    *out_w = p.w; *out_h = p.h;
    if (unknown_color && !p.bad_rows) p.bad_rows = 1;   // damaged, even if the rows lined up
    report_damage(p, err, err_len);
    return true;
}

bool read_png_grey16(const uint8_t *file, size_t size, std::vector<uint16_t> &grey, uint32_t *out_w, uint32_t *out_h,
                     char *err, size_t err_len) {
    PngRows p;
    if (!decode_png(file, size, &p, err, err_len)) return false;
    if (p.color == 3) {
        if (err && err_len) std::snprintf(err, err_len, "a palette holds colours, not values");
        return false;
    }
    grey.resize((size_t)p.w * p.h);
    const size_t step = (size_t)p.channels * p.depth / 8;
    for (uint32_t y = 0; y < p.h; ++y) {
        const uint8_t *s = &p.img[(size_t)y * p.stride];
        uint16_t *out = &grey[(size_t)y * p.w];
        for (uint32_t x = 0; x < p.w; ++x, s += step)
            out[x] = p.depth == 16 ? (uint16_t)(s[0] << 8 | s[1]) : (uint16_t)(s[0] * 257);
    }
    *out_w = p.w; *out_h = p.h;
    report_damage(p, err, err_len);
    return true;
}

bool read_png_file(const char *path, std::vector<uint8_t> &rgba, uint32_t *w, uint32_t *h,
                   char *err, size_t err_len) {
    std::vector<uint8_t> file;
    if (daifile::read(path, &file)) return read_png(file.data(), file.size(), rgba, w, h, err, err_len);
    if (err && err_len) std::snprintf(err, err_len, "cannot open %s", path);
    return false;
}

} // namespace daiimg
