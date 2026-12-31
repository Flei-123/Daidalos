// Font files (TrueType and OpenType) into an atlas of glyphs. See include/dai_font.h for the why.

#include "dai_font.h"

#include "font/font_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using daifont::Contour;
using daifont::Point;
using daifont::Reader;

namespace {

size_t find_table(const Reader &r, const char *tag) {
    uint16_t n = r.u16(4);
    for (uint16_t i = 0; i < n; ++i) {
        size_t rec = 12 + (size_t)i * 16;
        if (!std::memcmp(r.p + rec, tag, 4)) return r.u32(rec + 8);
    }
    return 0;
}

bool load_outlines(dai_font *f) {
    f->glyf = find_table(f->r, "glyf");
    f->loca = find_table(f->r, "loca");
    if (f->glyf && f->loca) return true;
    const size_t cff = find_table(f->r, "CFF ");
    return cff && daifont::cff_open(f->r, cff, &f->cff);
}

} // namespace

void daifont::contours_of(const dai_font *f, uint32_t gid, std::vector<Contour> &out) {
    if (f->glyf) glyf_contours(f, gid, out);
    else cff_contours(f->r, f->cff, gid, out);
}

extern "C" {

uint32_t dai_utf8_next(const char *s, uint32_t *offset) {
    if (!s || !offset) return 0;
    const unsigned char *p = (const unsigned char *)s + *offset;
    if (!*p) return 0;
    uint32_t cp = 0;
    int extra = 0;
    if (*p < 0x80) { cp = *p; extra = 0; }
    else if ((*p & 0xE0) == 0xC0) { cp = *p & 0x1F; extra = 1; }
    else if ((*p & 0xF0) == 0xE0) { cp = *p & 0x0F; extra = 2; }
    else if ((*p & 0xF8) == 0xF0) { cp = *p & 0x07; extra = 3; }
    else { ++*offset; return 0xFFFD; }
    for (int i = 1; i <= extra; ++i) {
        if ((p[i] & 0xC0) != 0x80) { *offset += 1; return 0xFFFD; }
        cp = (cp << 6) | (p[i] & 0x3F);
    }
    *offset += (uint32_t)extra + 1;
    return cp;
}

static dai_font *font_from_data(dai_font *f, float pixel_height, const uint32_t *ranges, uint32_t range_pairs,
                                char *err, size_t err_len);

dai_font *dai_font_load(const char *path, float pixel_height,
                        const uint32_t *ranges, uint32_t range_pairs,
                        char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_font * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    if (!path || pixel_height < 2.0f) return bail("bad arguments");

    FILE *fp = std::fopen(path, "rb");
    if (!fp) return bail("cannot open font file");
    dai_font *f = new dai_font();
    std::fseek(fp, 0, SEEK_END); long n = std::ftell(fp); std::fseek(fp, 0, SEEK_SET);
    f->data.resize((size_t)n);
    bool read_ok = std::fread(f->data.data(), 1, (size_t)n, fp) == (size_t)n;
    std::fclose(fp);
    if (!read_ok) { delete f; return bail("short read"); }
    return font_from_data(f, pixel_height, ranges, range_pairs, err, err_len);
}

static dai_font *font_from_data(dai_font *f, float pixel_height, const uint32_t *ranges, uint32_t range_pairs,
                                char *err, size_t err_len) {
    auto bail = [&](const char *m) -> dai_font * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    f->r.p = f->data.data();
    f->r.size = f->data.size();
    uint32_t tag = f->r.u32(0);
    const uint32_t TRUETYPE = 0x00010000, APPLE = 0x74727565, OPENTYPE_CFF = 0x4F54544F;     // "true", "OTTO"
    if (tag != TRUETYPE && tag != APPLE && tag != OPENTYPE_CFF) { delete f; return bail("not a TrueType or OpenType font"); }

    size_t head = find_table(f->r, "head"), hhea = find_table(f->r, "hhea");
    size_t maxp = find_table(f->r, "maxp");
    f->cmap = find_table(f->r, "cmap");
    f->hmtx = find_table(f->r, "hmtx");
    f->gpos = find_table(f->r, "GPOS");
    f->kern = find_table(f->r, "kern");
    if (!head || !hhea || !maxp || !f->cmap || !load_outlines(f)) { delete f; return bail("missing a required table"); }

    f->units_per_em = (float)f->r.u16(head + 18);
    if (f->units_per_em <= 0) f->units_per_em = 1000.0f;
    f->loca_long = f->r.s16(head + 50);
    f->num_glyphs = f->r.u16(maxp + 4);
    f->num_hmetrics = f->r.u16(hhea + 34);
    f->ascent = (float)f->r.s16(hhea + 4);
    f->descent = (float)f->r.s16(hhea + 6);
    f->line_gap = (float)f->r.s16(hhea + 8);
    f->scale = pixel_height / f->units_per_em;

    // Latin with its accents, typographic quotes and dashes, the euro and arrows
    static const uint32_t kDefault[] = { 32, 126, 160, 383, 0x2010, 0x2027, 0x2039, 0x203A, 0x20AC, 0x20AC,
                                         0x2190, 0x2193 };
    if (!ranges || !range_pairs) { ranges = kDefault; range_pairs = sizeof(kDefault) / sizeof(kDefault[0]) / 2; }

    // rasterise everything first, then pack: shelf packing needs the sizes
    struct Raster { uint32_t cp; std::vector<uint8_t> px; int w, h; float bx, by, adv; };
    std::vector<Raster> rasters;
    for (uint32_t rp = 0; rp < range_pairs; ++rp) {
        for (uint32_t cp = ranges[rp * 2]; cp <= ranges[rp * 2 + 1]; ++cp) {
            uint32_t gid = daifont::glyph_index(f, cp);
            std::vector<Contour> contours;
            daifont::contours_of(f, gid, contours);
            float minx = 1e30f, miny = 1e30f, maxx = -1e30f, maxy = -1e30f;
            for (Contour &c : contours)
                for (Point &p : c.pts) {
                    p.x *= f->scale; p.y *= f->scale;
                    minx = std::min(minx, p.x); maxx = std::max(maxx, p.x);
                    miny = std::min(miny, p.y); maxy = std::max(maxy, p.y);
                }
            uint16_t adv_units = f->num_hmetrics
                ? f->r.u16(f->hmtx + (size_t)std::min<uint32_t>(gid, (uint32_t)f->num_hmetrics - 1) * 4) : 0;
            Raster ras{};
            ras.cp = cp;
            ras.adv = adv_units * f->scale;
            if (contours.empty() || maxx <= minx || maxy <= miny) {
                ras.w = ras.h = 0; ras.bx = ras.by = 0;
            } else {
                float ox = std::floor(minx), oy = std::floor(miny);
                ras.w = (int)std::ceil(maxx - ox) + 1;
                ras.h = (int)std::ceil(maxy - oy) + 1;
                ras.bx = ox; ras.by = oy;
                daifont::rasterise(contours, ras.w, ras.h, ox, oy, ras.px);
            }
            rasters.push_back(std::move(ras));
        }
    }

    uint32_t atlas_w = 512;
    while (atlas_w < (uint32_t)pixel_height * 4) atlas_w *= 2;
    // The first 2x2 texels are reserved and filled SOLID. The UI draws every
    // solid rectangle - panel backgrounds, buttons, gizmo lines - by pointing
    // at a texel of this atlas, and the corner used to be an empty border
    // pixel: alpha 0, so every one of those rectangles was multiplied to
    // nothing and the whole interface was text floating over the scene with no
    // background behind it. A reserved white block costs four bytes and makes
    // "one texture for the entire UI" actually work.
    const uint32_t WHITE = 2;
    uint32_t x = WHITE + 1, y = 1, row_h = 0;
    for (const Raster &ras : rasters) {
        if (x + (uint32_t)ras.w + 1 >= atlas_w) { x = 1; y += row_h + 1; row_h = 0; }
        x += (uint32_t)ras.w + 1;
        row_h = std::max(row_h, (uint32_t)ras.h);
    }
    uint32_t atlas_h = 1;
    while (atlas_h < y + row_h + 1) atlas_h *= 2;

    f->aw = atlas_w; f->ah = atlas_h;
    f->atlas.assign((size_t)atlas_w * atlas_h, 0);
    for (uint32_t wy = 0; wy < WHITE; ++wy)
        for (uint32_t wx = 0; wx < WHITE; ++wx)
            f->atlas[(size_t)wy * atlas_w + wx] = 255;
    // Sample the middle of the block, so bilinear filtering never reaches the
    // transparent texels next to it.
    f->white_u = 0.5f * (float)WHITE / (float)atlas_w;
    f->white_v = 0.5f * (float)WHITE / (float)atlas_h;
    // Rewind to exactly where the measuring pass started, reserved block
    // included - one texel of drift here and a glyph lands on top of the white
    // block, which turns every panel background into a piece of a letter.
    x = WHITE + 1; y = 1; row_h = 0;
    for (const Raster &ras : rasters) {
        if (x + (uint32_t)ras.w + 1 >= atlas_w) { x = 1; y += row_h + 1; row_h = 0; }
        for (int gy = 0; gy < ras.h; ++gy)
            for (int gx = 0; gx < ras.w; ++gx)
                f->atlas[(size_t)(y + (uint32_t)gy) * atlas_w + (x + (uint32_t)gx)] = ras.px[(size_t)gy * ras.w + gx];

        dai_glyph g{};
        g.codepoint = ras.cp;
        g.u0 = (float)x / atlas_w;           g.v0 = (float)y / atlas_h;
        g.u1 = (float)(x + ras.w) / atlas_w; g.v1 = (float)(y + ras.h) / atlas_h;
        // y grows downwards on screen, upwards in font space
        g.x0 = ras.bx;            g.y0 = -(ras.by + (float)ras.h);
        g.x1 = ras.bx + ras.w;    g.y1 = -ras.by;
        g.advance = ras.adv;
        f->glyphs[ras.cp] = g;

        x += (uint32_t)ras.w + 1;
        row_h = std::max(row_h, (uint32_t)ras.h);
    }
    return f;
}

void dai_font_free(dai_font *f) { delete f; }

/* Divide every reported metric by `div`, leaving the ATLAS alone: the glyphs
 * keep their real pixels, the layout gets logical ones. f->scale is only read
 * by line_height/ascent after this point, so scaling it here is enough. */
static void font_to_logical(dai_font *f, float div) {
    if (!f || std::fabs(div - 1.0f) <= 0.0001f) return;   // below 1 too: a window under design size
    float inv = 1.0f / div;
    for (auto &kv : f->glyphs) {
        dai_glyph &g = kv.second;
        g.x0 *= inv; g.y0 *= inv; g.x1 *= inv; g.y1 *= inv; g.advance *= inv;
    }
    f->scale *= inv;
}

dai_font *dai_font_load_ui_scaled(float pixel_height, float scale,
                                  char *err, size_t err_len) {
    if (!(scale > 0.0f)) scale = 1.0f;
    /* Whole real pixels: a 16.25 px raster puts every baseline half a texel
     * off the grid, which is the blur this whole change exists to remove. */
    float real = (float)(int)(pixel_height * scale + 0.5f);
    if (real < 2.0f) real = 2.0f;
    dai_font *f = dai_font_load_ui(real, err, err_len);
    if (!f) return nullptr;
    font_to_logical(f, real / pixel_height);
    return f;
}

dai_font *dai_font_load_memory(const void *data, size_t size, float pixel_height, float scale,
                               char *err, size_t err_len) {
    if (!(scale > 0.0f)) scale = 1.0f;
    float real = (float)(int)(pixel_height * scale + 0.5f);
    if (real < 2.0f) real = 2.0f;
    if (!data || !size) {
        if (err && err_len) std::snprintf(err, err_len, "bad arguments");
        return nullptr;
    }
    dai_font *f = new dai_font();
    const uint8_t *bytes = (const uint8_t *)data;
    f->data.assign(bytes, bytes + size);
    f = font_from_data(f, real, nullptr, 0, err, err_len);
    if (f) font_to_logical(f, real / pixel_height);
    return f;
}

const char *dai_font_ui_path(void) {
    const char *override_path = std::getenv("DAI_FONT");
    if (override_path && override_path[0]) return override_path;
    // Every one of these is a font that ships with the operating system, so a
    // program using this needs nothing installed and nothing bundled.
    static const char *candidates[] = {
        // Windows
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/tahoma.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "C:/Windows/Fonts/verdana.ttf",
        // Linux
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/freefont/FreeSans.ttf",
        // macOS
        "/System/Library/Fonts/Helvetica.ttc",
        "/Library/Fonts/Arial.ttf",
    };
    for (const char *path : candidates) {
        FILE *fp = std::fopen(path, "rb");
        if (!fp) continue;
        std::fclose(fp);
        return path;
    }
    return nullptr;
}

dai_font *dai_font_load_ui(float pixel_height, char *err, size_t err_len) {
    const char *path = dai_font_ui_path();
    if (!path) {
        if (err && err_len)
            std::snprintf(err, err_len,
                          "no system UI font found - tried Segoe UI, Tahoma, Arial, DejaVu Sans, "
                          "Liberation Sans and FreeSans; set DAI_FONT to a .ttf to override");
        return nullptr;
    }
    char why[128] = { 0 };
    dai_font *f = dai_font_load(path, pixel_height, nullptr, 0, why, sizeof(why));
    if (!f && err && err_len) std::snprintf(err, err_len, "%s could not be loaded: %s", path, why);
    return f;
}

void dai_font_white_uv(const dai_font *f, float *u, float *v) {
    if (u) *u = f ? f->white_u : 0.0f;
    if (v) *v = f ? f->white_v : 0.0f;
}

const uint8_t *dai_font_atlas(const dai_font *f, uint32_t *w, uint32_t *h) {
    if (!f) return nullptr;
    if (w) *w = f->aw;
    if (h) *h = f->ah;
    return f->atlas.data();
}

const uint8_t *dai_font_atlas_rgba(dai_font *f, uint32_t *w, uint32_t *h) {
    if (!f) return nullptr;
    if (f->atlas_rgba.size() != f->atlas.size() * 4) {
        f->atlas_rgba.resize(f->atlas.size() * 4);
        for (size_t i = 0; i < f->atlas.size(); ++i) {
            f->atlas_rgba[i*4+0] = 255; f->atlas_rgba[i*4+1] = 255;
            f->atlas_rgba[i*4+2] = 255; f->atlas_rgba[i*4+3] = f->atlas[i];
        }
    }
    if (w) *w = f->aw;
    if (h) *h = f->ah;
    return f->atlas_rgba.data();
}

const dai_glyph *dai_font_glyph(const dai_font *f, uint32_t cp) {
    if (!f) return nullptr;
    auto it = f->glyphs.find(cp);
    if (it != f->glyphs.end()) return &it->second;
    it = f->glyphs.find('?');
    return it != f->glyphs.end() ? &it->second : nullptr;
}

float dai_font_line_height(const dai_font *f) {
    if (!f) return 0.0f;
    // Whole pixels. A 19.5 px font's line height is 21.7 - a baseline that
    // sits half a texel off the grid, which is exactly the smear the user
    // calls "blurry". The texture is already snapped to whole pixels, so the
    // layout follows it.
    return (float)(int)((f->ascent - f->descent + f->line_gap) * f->scale + 0.9999f);
}
float dai_font_ascent(const dai_font *f) {
    if (!f) return 0.0f;
    return (float)(int)(f->ascent * f->scale + 0.9999f);
}

float dai_font_kerning(const dai_font *f, uint32_t left, uint32_t right) {
    if (!f) return 0.0f;
    // The font's tables are searched from the front, and a line of text asks again in every picture.
    const auto known = f->pairs.emplace((uint64_t)left << 32 | right, 0.0f);
    if (known.second)
        known.first->second =
            (float)daifont::pair_adjustment(f, daifont::glyph_index(f, left), daifont::glyph_index(f, right)) * f->scale;
    return known.first->second;
}

float dai_font_measure(const dai_font *f, const char *utf8, uint32_t *count) {
    if (!f || !utf8) return 0.0f;
    float w = 0.0f;
    uint32_t off = 0, n = 0;
    for (;;) {
        uint32_t cp = dai_utf8_next(utf8, &off);
        if (!cp) break;
        const dai_glyph *g = dai_font_glyph(f, cp);
        if (g) { w += g->advance; ++n; }
    }
    if (count) *count = n;
    return w;
}

} // extern "C"
