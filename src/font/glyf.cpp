// TrueType outlines (the glyf table): quadratic curves, composite glyphs.
#include "font_data.hpp"

#include <cstdint>

namespace daifont {
namespace {

size_t glyph_offset(const dai_font *f, uint32_t gid, uint32_t *len) {
    if (gid >= f->num_glyphs) return 0;
    size_t a, b;
    if (f->loca_long) { a = f->r.u32(f->loca + (size_t)gid * 4); b = f->r.u32(f->loca + (size_t)gid * 4 + 4); }
    else { a = (size_t)f->r.u16(f->loca + (size_t)gid * 2) * 2; b = (size_t)f->r.u16(f->loca + (size_t)gid * 2 + 2) * 2; }
    if (b <= a) { *len = 0; return 0; }
    *len = (uint32_t)(b - a);
    return f->glyf + a;
}

// Reads one glyph's contours in font units. Composite glyphs recurse.
bool load_contours(const dai_font *f, uint32_t gid, std::vector<Contour> &out, int depth) {
    if (depth > 4) return false;
    uint32_t len = 0;
    size_t off = glyph_offset(f, gid, &len);
    if (!off || !len) return true;                    // empty glyph, e.g. space
    const Reader &r = f->r;
    int16_t ncont = r.s16(off);

    if (ncont < 0) {                                   // composite
        size_t p = off + 10;
        for (;;) {
            uint16_t flags = r.u16(p), idx = r.u16(p + 2);
            p += 4;
            float dx, dy;
            if (flags & 1) { dx = (float)r.s16(p); dy = (float)r.s16(p + 2); p += 4; }
            else { dx = (float)(int8_t)r.u8(p); dy = (float)(int8_t)r.u8(p + 1); p += 2; }
            float a = 1, b = 0, c = 0, d = 1;
            if (flags & 8) { a = d = r.s16(p) / 16384.0f; p += 2; }
            else if (flags & 0x40) { a = r.s16(p) / 16384.0f; d = r.s16(p + 2) / 16384.0f; p += 4; }
            else if (flags & 0x80) {
                a = r.s16(p) / 16384.0f; b = r.s16(p+2) / 16384.0f;
                c = r.s16(p+4) / 16384.0f; d = r.s16(p+6) / 16384.0f; p += 8;
            }
            std::vector<Contour> sub;
            load_contours(f, idx, sub, depth + 1);
            for (Contour &ct : sub) {
                for (Point &pt : ct.pts) {
                    float x = pt.x, y = pt.y;
                    pt.x = a * x + c * y + dx;
                    pt.y = b * x + d * y + dy;
                }
                out.push_back(std::move(ct));
            }
            if (!(flags & 0x20)) break;
        }
        return true;
    }

    size_t p = off + 10;
    std::vector<uint16_t> ends((size_t)ncont);
    for (int i = 0; i < ncont; ++i) { ends[(size_t)i] = r.u16(p); p += 2; }
    uint16_t ins = r.u16(p); p += 2 + ins;
    uint32_t npts = (uint32_t)ends.back() + 1;

    std::vector<uint8_t> flags;
    flags.reserve(npts);
    while (flags.size() < npts) {
        uint8_t fl = r.u8(p++);
        flags.push_back(fl);
        if (fl & 8) { uint8_t rep = r.u8(p++); for (uint8_t i = 0; i < rep && flags.size() < npts; ++i) flags.push_back(fl); }
    }
    std::vector<float> xs(npts), ys(npts);
    int16_t v = 0;
    for (uint32_t i = 0; i < npts; ++i) {
        uint8_t fl = flags[i];
        if (fl & 2) { uint8_t d = r.u8(p++); v = (int16_t)((fl & 16) ? v + d : v - d); }
        else if (!(fl & 16)) { v = (int16_t)(v + r.s16(p)); p += 2; }
        xs[i] = (float)v;
    }
    v = 0;
    for (uint32_t i = 0; i < npts; ++i) {
        uint8_t fl = flags[i];
        if (fl & 4) { uint8_t d = r.u8(p++); v = (int16_t)((fl & 32) ? v + d : v - d); }
        else if (!(fl & 32)) { v = (int16_t)(v + r.s16(p)); p += 2; }
        ys[i] = (float)v;
    }

    uint32_t start = 0;
    for (int ci = 0; ci < ncont; ++ci) {
        uint32_t end = ends[(size_t)ci];
        Contour c;
        std::vector<Point> raw;
        for (uint32_t i = start; i <= end; ++i) raw.push_back({ xs[i], ys[i], (flags[i] & 1) != 0 });
        if (!raw.empty()) {
            // TrueType allows a contour to start off curve; synthesise a point
            if (!raw[0].on_curve) {
                Point mid = raw.back().on_curve ? raw.back()
                          : Point{ (raw[0].x + raw.back().x) * 0.5f, (raw[0].y + raw.back().y) * 0.5f, true };
                raw.insert(raw.begin(), mid);
            }
            c.pts.push_back(raw[0]);
            for (size_t i = 1; i <= raw.size(); ++i) {
                Point cur = raw[i % raw.size()];
                if (cur.on_curve) { c.pts.push_back(cur); continue; }
                Point next = raw[(i + 1) % raw.size()];
                Point endp = next.on_curve ? next
                           : Point{ (cur.x + next.x) * 0.5f, (cur.y + next.y) * 0.5f, true };
                flatten_quad(c.pts, c.pts.back(), cur, endp);
                if (next.on_curve) ++i;
            }
            out.push_back(std::move(c));
        }
        start = end + 1;
    }
    return true;
}

}  // namespace

bool glyf_contours(const dai_font *f, uint32_t gid, std::vector<Contour> &out) {
    return load_contours(f, gid, out, 0);
}

}  // namespace daifont
