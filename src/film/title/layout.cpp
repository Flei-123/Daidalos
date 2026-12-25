#include "layout.hpp"

#include "curve.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const float SIZE = 0.05f, MIDDLE = 0.86f, MARGIN = 0.06f;

std::set<uint32_t> letters_of(const Title &title) {
    std::set<uint32_t> out{ ' ', '?' };
    for (const std::string &row : title.rows) {
        uint32_t at = 0;
        while (uint32_t cp = dai_utf8_next(row.c_str(), &at)) out.insert(cp);
    }
    return out;
}

struct Row {
    std::vector<std::vector<Letter>> words;     // x relative to the row's start
    float width = 0;
};

Row set_row(const std::string &text, const dai_font *font, float spacing) {
    Row row;
    float pen = 0;
    uint32_t at = 0, before = 0;
    bool in_word = false;
    while (uint32_t cp = dai_utf8_next(text.c_str(), &at)) {
        const dai_glyph *glyph = dai_font_glyph(font, cp);
        if (!glyph) continue;
        if (before) pen += dai_font_kerning(font, before, cp) + spacing;
        before = cp;
        if (cp != ' ') {
            if (!in_word) row.words.emplace_back();
            row.words.back().push_back({ cp, pen, 0 });
            row.width = pen + glyph->advance;       // trailing blanks do not count
        }
        in_word = cp != ' ';
        pen += glyph->advance;
    }
    return row;
}

Box ink_of(const std::vector<std::vector<Letter>> &words, const dai_font *font) {
    Box box{ 1e30f, 1e30f, -1e30f, -1e30f };
    for (const auto &word : words)
        for (const Letter &letter : word) {
            const dai_glyph *g = dai_font_glyph(font, letter.codepoint);
            if (!g || g->x1 <= g->x0) continue;
            box.left = std::min(box.left, letter.x + g->x0);
            box.right = std::max(box.right, letter.x + g->x1);
            box.top = std::min(box.top, letter.baseline + g->y0);
            box.bottom = std::max(box.bottom, letter.baseline + g->y1);
        }
    return box;
}

void add_row(Row &row, float left, float baseline, Layout *out) {
    for (auto &word : row.words)
        for (Letter &letter : word) {
            letter.x += left;
            letter.baseline = baseline;
        }
    const Box ink = ink_of(row.words, out->font);
    if (!ink.empty()) {
        out->rows.push_back(ink);
        Box &all = out->block;
        all = all.empty() ? ink : Box{ std::min(all.left, ink.left), std::min(all.top, ink.top),
                                       std::max(all.right, ink.right), std::max(all.bottom, ink.bottom) };
    }
    for (auto &word : row.words) out->words.push_back(std::move(word));
}

float side_of(Align align) { return align == Align::LEFT ? 0.0f : align == Align::RIGHT ? 1.0f : 0.5f; }

}  // namespace

float title_value(const Track &track, double local, float fallback) {
    std::vector<float> v;
    if (track.keys.empty() || !sample_track(track, local, NodePlace(), &v)) return fallback;
    return v[0];
}

bool lay_out(const Title &title, double local, int width, int height, FontCache &fonts, Layout *out,
             std::string *error) {
    const TitleStyle &style = title.style;
    *out = Layout{};
    out->size = title_value(style.size, local, SIZE) * height;
    out->font = fonts.get(style.font, out->size, letters_of(title), error);
    if (!out->font) return false;
    const float side = side_of(style.align);
    const float anchor_x = title_value(style.x, local, MARGIN + side * (1 - 2 * MARGIN)) * width;
    const float middle = title_value(style.y, local, MIDDLE) * height;
    const float spacing = title_value(style.tracking, local, 0) * out->size;
    const float step = style.leading * out->size;
    // the baseline that puts ascender and descender evenly around the row's middle
    const float drop = dai_font_ascent(out->font) - dai_font_line_height(out->font) / 2;
    for (size_t i = 0; i < title.rows.size(); ++i) {
        Row row = set_row(title.rows[i], out->font, spacing);
        const float centre = middle + ((float)i - (title.rows.size() - 1) / 2.0f) * step;
        // whole pixels: a letter between two of them is soft
        add_row(row, std::round(anchor_x - side * row.width), std::round(centre + drop), out);
    }
    return true;
}

}  // namespace daifilm
