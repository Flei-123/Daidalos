// Which glyph draws a codepoint.
#include "font_data.hpp"

namespace daifont {

uint32_t glyph_index(const dai_font *f, uint32_t cp) {
    if (!f->cmap) return 0;
    const Reader &r = f->r;
    uint16_t n = r.u16(f->cmap + 2);
    size_t best = 0;
    int best_score = -1;
    for (uint16_t i = 0; i < n; ++i) {
        size_t rec = f->cmap + 4 + (size_t)i * 8;
        uint16_t plat = r.u16(rec), enc = r.u16(rec + 2);
        size_t off = f->cmap + r.u32(rec + 4);
        int score = (plat == 3 && enc == 10) ? 4 : (plat == 3 && enc == 1) ? 3 :
                    (plat == 0) ? 2 : 1;
        if (score > best_score) { best_score = score; best = off; }
    }
    if (!best) return 0;
    uint16_t format = r.u16(best);
    if (format == 4) {
        uint16_t segx2 = r.u16(best + 6);
        size_t ends = best + 14, starts = ends + segx2 + 2;
        size_t deltas = starts + segx2, ranges = deltas + segx2;
        for (uint16_t s = 0; s < segx2 / 2; ++s) {
            uint16_t end = r.u16(ends + (size_t)s * 2);
            if (cp > end) continue;
            uint16_t start = r.u16(starts + (size_t)s * 2);
            if (cp < start) return 0;
            uint16_t delta = r.u16(deltas + (size_t)s * 2);
            uint16_t range = r.u16(ranges + (size_t)s * 2);
            if (!range) return (uint16_t)(cp + delta);
            size_t addr = ranges + (size_t)s * 2 + range + (cp - start) * 2;
            uint16_t g = r.u16(addr);
            return g ? (uint16_t)(g + delta) : 0;
        }
        return 0;
    }
    if (format == 12) {
        uint32_t groups = r.u32(best + 12);
        for (uint32_t g = 0; g < groups; ++g) {
            size_t rec = best + 16 + (size_t)g * 12;
            uint32_t s = r.u32(rec), e = r.u32(rec + 4), gi = r.u32(rec + 8);
            if (cp >= s && cp <= e) return gi + (cp - s);
        }
    }
    return 0;
}

}  // namespace daifont
