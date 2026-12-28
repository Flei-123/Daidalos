// Measures of single glyphs, for those who set words from the outlines.
#include "font_data.hpp"

#include <algorithm>

namespace daifont {

uint32_t advance_of(const dai_font *f, uint32_t gid) {
    if (!f->num_hmetrics) return 0;
    const uint32_t column = std::min<uint32_t>(gid, f->num_hmetrics - 1u);
    return f->r.u16(f->hmtx + static_cast<size_t>(column) * 4);
}

double capital_height(const dai_font *f) {
    std::vector<Contour> contours;
    contours_of(f, glyph_index(f, 'H'), contours);
    double top = 0;
    for (const Contour &c : contours)
        for (const Point &p : c.pts) top = std::max(top, static_cast<double>(p.y));
    return top > 0 ? top : 0.7 * f->units_per_em;
}

}  // namespace daifont
