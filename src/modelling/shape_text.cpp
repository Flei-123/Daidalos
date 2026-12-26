// Words as solid letters: the outlines of a font file given a depth. Signs, prices,
// posters. Every letter is a closed body of its own.
#include "dai_font.h"
#include "flat.hpp"
#include "font/font_data.hpp"
#include "shapes.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

namespace daimodel {

namespace {

using Ring = std::vector<Point>;

struct Font {
    std::unique_ptr<dai_font, void (*)(dai_font *)> file{ nullptr, dai_font_free };
    double unit = 1;                /* metres per font unit */
};

struct Style {
    double height, tracking, leading, arc, align;
};

uint32_t advance_of(const dai_font *f, uint32_t gid) {
    const uint32_t column = std::min<uint32_t>(gid, f->num_hmetrics ? f->num_hmetrics - 1u : 0u);
    return f->num_hmetrics ? f->r.u16(f->hmtx + static_cast<size_t>(column) * 4) : 0;
}

double capital_height(const dai_font *f) {
    std::vector<daifont::Contour> contours;
    daifont::contours_of(f, daifont::glyph_index(f, 'H'), contours);
    double top = 0;
    for (const daifont::Contour &c : contours)
        for (const daifont::Point &p : c.pts) top = std::max(top, static_cast<double>(p.y));
    return top > 0 ? top : 0.7 * f->units_per_em;
}

bool open_font(const Json &spec, const ShapeContext &ctx, double height, Font &out, std::string *err) {
    const std::string name = text(spec, "font");
    if (name.empty()) return fail(err, "text needs a \"font\", a .ttf or .otf file seen from the recipe");
    const std::string path = name[0] == '/' || ctx.folder.empty() ? name : ctx.folder + "/" + name;
    const float smallest = 2;       /* pixels: its atlas is not needed here */
    const uint32_t range[2] = { 'H', 'H' };
    char why[256] = { 0 };
    out.file.reset(dai_font_load(path.c_str(), smallest, range, 1, why, sizeof(why)));
    if (!out.file) return fail(err, "font " + name + ": " + why);
    out.unit = height / capital_height(out.file.get());
    return true;
}

/* A font file flattens its curves for the finest size anyone asks for; a sign
 * needs the corners that move its outline by more than `least` metres. Sides shorter
 * than `side` go as well: a rim wider than they are would turn them around. */
Ring simpler(Ring ring, double least, double side) {
    const auto distance = [](Point a, Point b) { return std::hypot(a.x - b.x, a.y - b.y); };
    while (ring.size() > 1 && distance(ring.front(), ring.back()) < side) ring.pop_back();
    Ring out;
    const size_t n = ring.size();
    for (size_t i = 0; i < n; ++i) {
        const Point before = out.empty() ? ring[n - 1] : out.back(), at = ring[i], after = ring[(i + 1) % n];
        if (distance(at, before) < side) continue;
        const Point along = unit(after - before);
        const bool goes_on = (at - before).x * along.x + (at - before).y * along.y > 0;
        const double off = std::fabs(turn(along, at - before));
        if (goes_on && (off < least * 0.01 || (off < least && distance(after, before) < least * 40))) continue;
        out.push_back(at);
    }
    return out;
}

bool contains(const Ring &ring, Point p) {
    bool in = false;
    for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++)
        if ((ring[i].y > p.y) != (ring[j].y > p.y) &&
            p.x < (ring[j].x - ring[i].x) * (p.y - ring[i].y) / (ring[j].y - ring[i].y) + ring[i].x) in = !in;
    return in;
}

/* Outlines with their holes. Which is which follows from what lies in what: fonts
 * do not agree on the direction. */
std::vector<std::vector<Ring>> bodies_of(const std::vector<Ring> &rings) {
    std::vector<size_t> depth(rings.size(), 0);
    for (size_t i = 0; i < rings.size(); ++i)
        for (size_t j = 0; j < rings.size(); ++j)
            if (i != j && contains(rings[j], rings[i][0])) ++depth[i];
    std::vector<std::vector<Ring>> out;
    for (size_t i = 0; i < rings.size(); ++i) {
        if (depth[i] % 2) continue;
        std::vector<Ring> body{ rings[i] };
        if (area(body[0]) < 0) std::reverse(body[0].begin(), body[0].end());
        for (size_t j = 0; j < rings.size(); ++j) {
            if (depth[j] != depth[i] + 1 || !contains(rings[i], rings[j][0])) continue;
            body.push_back(rings[j]);
            if (area(body.back()) > 0) std::reverse(body.back().begin(), body.back().end());
        }
        out.push_back(body);
    }
    return out;
}

struct Letter { uint32_t glyph; double x, width; };

/* Letters of one row from x = 0, and how long it is. */
std::vector<Letter> set_row(const Font &font, const std::string &row, const Style &style, double *length) {
    const dai_font *f = font.file.get();
    std::vector<Letter> out;
    double x = 0;
    uint32_t at = 0;
    while (const uint32_t cp = dai_utf8_next(row.c_str(), &at)) {
        const uint32_t glyph = daifont::glyph_index(f, cp);
        if (!out.empty()) x += daifont::pair_adjustment(f, out.back().glyph, glyph) * font.unit + style.tracking * style.height;
        const double width = advance_of(f, glyph) * font.unit;
        out.push_back({ glyph, x, width });
        x += width;
    }
    *length = x;
    return out;
}

/* On an arc of radius `arc` around a point below (or above, if negative) the row. */
void bend(TriMesh &m, double middle, double y, const Style &style) {
    if (style.arc == 0) { transform(m, v3(middle, y, 0), v3(0, 0, 0), v3(1, 1, 1)); return; }
    const double angle = middle / style.arc;
    const double radius = style.arc + y;
    transform(m, v3(radius * std::sin(angle), radius * std::cos(angle) - style.arc, 0),
              v3(0, 0, -angle * 180 / 3.14159265358979323846), v3(1, 1, 1));
}

bool add_letter(const Font &font, const Letter &letter, const Json &spec, double height, TriMesh &out, std::string *err) {
    std::vector<daifont::Contour> contours;
    daifont::contours_of(font.file.get(), letter.glyph, contours);
    std::vector<Ring> rings;
    const double least = height * number(spec, "coarse", 0.004), shortest = std::max(least / 2, 1.5 * number(spec, "rim", 0));
    for (const daifont::Contour &c : contours) {
        Ring ring;
        for (const daifont::Point &p : c.pts) ring.push_back({ p.x * font.unit - letter.width / 2, p.y * font.unit });
        ring = simpler(ring, least, shortest);
        if (ring.size() > 2) rings.push_back(ring);
    }
    for (const std::vector<Ring> &body : bodies_of(rings))
        if (!extrude(body, spec, out, err)) return false;
    return true;
}

double share_before(const std::string &align) { return align == "left" ? 0.0 : align == "right" ? 1.0 : 0.5; }

std::vector<std::string> rows_of(const std::string &words) {
    std::vector<std::string> rows(1);
    for (char c : words)
        if (c == '\n') rows.emplace_back(); else rows.back() += c;
    return rows;
}

} // namespace

bool build_text(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const Style style{ number(spec, "height", 0.1), number(spec, "tracking", 0), number(spec, "leading", 1.5),
                       number(spec, "arc", 0), share_before(text(spec, "align", "middle")) };
    if (style.height <= 0) return fail(err, "the \"height\" of a capital letter is above 0");
    Font font;
    if (!open_font(spec, ctx, style.height, font, err)) return false;
    double y = 0;
    for (const std::string &row : rows_of(text(spec, "text"))) {
        double length = 0;
        for (const Letter &letter : set_row(font, row, style, &length)) {
            TriMesh one;
            if (!add_letter(font, letter, spec, style.height, one, err)) return false;
            bend(one, letter.x + letter.width / 2 - length * style.align, y, style);
            append(out, one);
        }
        y -= style.leading * style.height;
    }
    return !out.empty() || fail(err, "text without letters");
}

} // namespace daimodel
