#include "painter.hpp"

#include <algorithm>
#include <cmath>

namespace daiui {
namespace {

constexpr float PI = 3.14159265f;
constexpr int CORNER_STEPS = 8;
constexpr float FEATHER = 0.75f;        // pixels of soft edge around round shapes

uint32_t channel(uint32_t c, int i) { return (c >> (8 * i)) & 255u; }

}  // namespace

uint32_t with_alpha(uint32_t color, float alpha) {
    const float a = (float)channel(color, 3) * std::max(0.0f, std::min(1.0f, alpha));
    return (color & 0x00FFFFFFu) | ((uint32_t)(a + 0.5f) << 24);
}

uint32_t mix(uint32_t a, uint32_t b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i)
        out |= (uint32_t)((float)channel(a, i) + ((float)channel(b, i) - (float)channel(a, i)) * t + 0.5f) << (8 * i);
    return out;
}

Rect Painter::scaled(const Rect &r) const {
    return { r.x * scale_, r.y * scale_, r.w * scale_, r.h * scale_ };
}

void Painter::solid_from(const Face &face) {
    white_texture_ = face.texture;
    if (face.font) dai_font_white_uv(face.font, &white_u_, &white_v_);
}

bool Painter::unclipped(const Point *points, size_t count) const {
    for (size_t i = 0; i < count; ++i)
        if (!(points[i].x >= clip_.x && points[i].x <= clip_.x + clip_.w &&
              points[i].y >= clip_.y && points[i].y <= clip_.y + clip_.h)) return false;
    return true;
}

// Sutherland-Hodgman against the clip rectangle, colours and texture places carried along.
const std::vector<Painter::Point> &Painter::clipped(const Point *points, size_t count) {
    const float limit[4] = { clip_.x, -(clip_.x + clip_.w), clip_.y, -(clip_.y + clip_.h) };
    cut_.assign(points, points + count);
    for (int side = 0; side < 4 && cut_.size() >= 3; ++side) {
        auto inside = [&](const Point &p) {
            const float v = side < 2 ? p.x : p.y;
            return (side % 2 ? -v : v) - limit[side];
        };
        kept_.clear();
        for (size_t i = 0; i < cut_.size(); ++i) {
            const Point &a = cut_[i], &b = cut_[(i + 1) % cut_.size()];
            const float da = inside(a), db = inside(b);
            if (da >= 0) kept_.push_back(a);
            if ((da >= 0) == (db >= 0)) continue;
            const float t = da / (da - db);
            kept_.push_back({ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.u + (b.u - a.u) * t,
                              a.v + (b.v - a.v) * t, mix(a.color, b.color, t) });
        }
        cut_.swap(kept_);
    }
    return cut_;
}

// Every letter and every step of a round corner comes through here, thousands in a picture:
// what lies inside the clip rectangle goes straight to the triangles.
void Painter::polygon(uint32_t texture, const Point *points, size_t count) {
    if (!unclipped(points, count)) {
        const std::vector<Point> &left = clipped(points, count);
        points = left.data();
        count = left.size();
    }
    if (count < 3) return;
    if (out_.empty() || out_.back().texture != texture) out_.push_back({ texture, {} });
    std::vector<dai_ui_vertex> &v = out_.back().vertices;
    for (size_t i = 1; i + 1 < count; ++i)
        for (const Point *p : { &points[0], &points[i], &points[i + 1] })
            v.push_back({ p->x, p->y, p->u, p->v, p->color });
}

std::vector<Painter::Point> Painter::outline(const Rect &r, float radius) const {
    radius = std::max(0.0f, std::min(radius, std::min(r.w, r.h) * 0.5f));
    std::vector<Point> out;
    const float cx[4] = { r.x + r.w - radius, r.x + radius, r.x + radius, r.x + r.w - radius };
    const float cy[4] = { r.y + r.h - radius, r.y + r.h - radius, r.y + radius, r.y + radius };
    for (int corner = 0; corner < 4; ++corner)
        for (int i = 0; i <= CORNER_STEPS; ++i) {
            const float a = PI * 0.5f * ((float)corner + (float)i / CORNER_STEPS);
            out.push_back({ cx[corner] + std::cos(a) * radius, cy[corner] + std::sin(a) * radius,
                            white_u_, white_v_, 0 });
        }
    return out;
}

void Painter::ring(const std::vector<Point> &inner, const std::vector<Point> &outer) {
    for (size_t i = 0; i < inner.size(); ++i) {
        const size_t j = (i + 1) % inner.size();
        const Point step[4] = { outer[i], outer[j], inner[j], inner[i] };
        polygon(white_texture_, step, 4);
    }
}

void Painter::fill(const Rect &r, float radius, const Fill &f, float opacity) {
    if (!f.visible() || r.w <= 0 || r.h <= 0) return;
    const Rect p = scaled(r);
    const float a = f.angle * PI / 180.0f, dx = std::sin(a), dy = -std::cos(a);
    const float half = std::max(1.0f, (std::fabs(dx) * p.w + std::fabs(dy) * p.h) * 0.5f);
    auto colored = [&](std::vector<Point> points, float alpha) {
        for (Point &q : points) {
            const float t = ((q.x - p.x - p.w * 0.5f) * dx + (q.y - p.y - p.h * 0.5f) * dy) / (2 * half) + 0.5f;
            q.color = with_alpha(mix(f.from, f.to, t), alpha);
        }
        return points;
    };
    const float round = radius * scale_;
    const std::vector<Point> body = colored(outline(p, round), opacity);
    polygon(white_texture_, body.data(), body.size());
    if (round <= 0) return;
    ring(colored(outline(p, round), opacity),
         colored(outline({ p.x - FEATHER, p.y - FEATHER, p.w + 2 * FEATHER, p.h + 2 * FEATHER }, round + FEATHER), 0));
}

void Painter::rect(const Rect &r, float radius, uint32_t color) { fill(r, radius, Fill{ color, color, 180 }, 1); }

void Painter::border(const Rect &r, float radius, float width, uint32_t color) {
    if (width <= 0 || !(color >> 24)) return;
    const Rect p = scaled(r);
    const float w = std::max(1.0f, std::floor(width * scale_ + 0.5f)), round = radius * scale_;
    std::vector<Point> outer = outline(p, round),
                       inner = outline({ p.x + w, p.y + w, p.w - 2 * w, p.h - 2 * w }, round - w);
    for (Point &q : outer) q.color = color;
    for (Point &q : inner) q.color = color;
    ring(inner, outer);
}

void Painter::shadow(const Rect &r, float radius, float drop, float blur, uint32_t color) {
    if (!(color >> 24) || blur <= 0) return;
    const Rect p = scaled({ r.x, r.y + drop, r.w, r.h });
    const float b = blur * scale_, round = radius * scale_;
    std::vector<Point> inner = outline({ p.x + b * 0.5f, p.y + b * 0.5f, p.w - b, p.h - b }, round),
                       outer = outline({ p.x - b * 0.5f, p.y - b * 0.5f, p.w + b, p.h + b }, round + b);
    for (Point &q : inner) q.color = color;
    for (Point &q : outer) q.color = color & 0x00FFFFFFu;
    polygon(white_texture_, inner.data(), inner.size());
    ring(inner, outer);
}

void Painter::line(float x0, float y0, float x1, float y1, float width, uint32_t color) {
    const float dx = x1 - x0, dy = y1 - y0, length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0) return;
    const float nx = -dy / length * width * 0.5f * scale_, ny = dx / length * width * 0.5f * scale_;
    auto at = [&](float x, float y, float side) {
        return Point{ x * scale_ + nx * side, y * scale_ + ny * side, white_u_, white_v_, color };
    };
    const Point bar[4] = { at(x0, y0, 1), at(x1, y1, 1), at(x1, y1, -1), at(x0, y0, -1) };
    polygon(white_texture_, bar, 4);
}

void Painter::image(const Rect &r, float radius, uint32_t texture, uint32_t tint) {
    const Rect p = scaled(r);
    if (p.w <= 0 || p.h <= 0) return;
    std::vector<Point> points = outline(p, radius * scale_);
    for (Point &q : points) {
        q.u = (q.x - p.x) / p.w;
        q.v = (q.y - p.y) / p.h;
        q.color = tint;
    }
    polygon(texture, points.data(), points.size());
}

void Painter::quad(uint32_t texture, const Rect &p, const Rect &uv, uint32_t color) {
    const Point corners[4] = { { p.x, p.y, uv.x, uv.y, color }, { p.x + p.w, p.y, uv.x + uv.w, uv.y, color },
                               { p.x + p.w, p.y + p.h, uv.x + uv.w, uv.y + uv.h, color },
                               { p.x, p.y + p.h, uv.x, uv.y + uv.h, color } };
    polygon(texture, corners, 4);
}

// Returns the advance in units.
float Painter::glyphs(const Face &face, float x, float y, const char *utf8, size_t length, uint32_t color) {
    const std::string text(utf8, length);
    float pen = x;
    const float baseline = y + dai_font_ascent(face.font);
    uint32_t offset = 0, before = 0;
    while (uint32_t code = dai_utf8_next(text.c_str(), &offset)) {
        const dai_glyph *g = dai_font_glyph(face.font, code);
        if (!g) { pen += face.size * 0.6f; continue; }
        if (before) pen += dai_font_kerning(face.font, before, code);
        // on a whole real pixel, or the filter smears every edge over two
        const Rect p{ std::floor((pen + g->x0) * scale_ + 0.5f), std::floor((baseline + g->y0) * scale_ + 0.5f),
                      (g->x1 - g->x0) * scale_, (g->y1 - g->y0) * scale_ };
        if (g->x1 > g->x0) quad(face.texture, p, { g->u0, g->v0, g->u1 - g->u0, g->v1 - g->v0 }, color);
        pen += g->advance;
        before = code;
    }
    return pen - x;
}

void Painter::text(const Face &face, float x, float y, const std::string &words, const RichStyle *styles,
                   uint32_t color, uint32_t shade, bool bold) {
    if (!face.font) return;
    const float th = face.size, rule = std::max(1.0f, th * 0.075f), drop = std::max(1.0f, th * 0.05f);
    for (size_t from = 0; from < words.size();) {
        const RichStyle style = styles ? styles[from] : RichStyle{};
        size_t to = from + 1;
        while (to < words.size() && (!styles || styles[to] == style)) ++to;
        const uint32_t own = style.color ? with_alpha(style.color, (float)(color >> 24) / 255.0f) : color;
        if (shade >> 24) glyphs(face, x + drop, y + drop, words.data() + from, to - from, shade);
        const float width = glyphs(face, x, y, words.data() + from, to - from, own);
        // one face only: bold is the run again, a hair to the right
        if (bold || (style.flags & RICH_BOLD))
            glyphs(face, x + std::max(0.6f, th * 0.035f), y, words.data() + from, to - from, own);
        if (style.flags & RICH_UNDERLINE) rect({ x, y + th * 1.02f, width, rule }, 0, own);
        if (style.flags & RICH_STRIKE) rect({ x, y + th * 0.6f, width, rule }, 0, own);
        x += width;
        from = to;
    }
}

}  // namespace daiui
