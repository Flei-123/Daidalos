// Boxes to triangles: surfaces, text and what each element shows of its value.
#include "context.hpp"
#include "painter.hpp"
#include "paint_ops.hpp"

#include <algorithm>

namespace daiui {
namespace {

struct Canvas {
    Painter &painter;
    Context::Data &data;
    const View &view;
    float opacity, rise;

    const Face &face(const Style &s, float size) const { return data.fonts.face(s.font, size, view.scale); }
    Image picture(const std::string &path) const {
        return !path.empty() && data.host.image ? data.host.image(path) : Image{};
    }
};

uint32_t tint_of(const Box &box, const Screen &screen) {
    const char *prop = screen.press == box.id ? "press_tint" : screen.hover == box.id ? "hover_tint" : "tint";
    uint32_t tint = 0;
    if (!parse_color(box.node.string(prop), &tint) && !parse_color(box.node.string("tint"), &tint))
        tint = 0xFFFFFFFFu;
    return tint;
}

void draw_picture(Canvas &c, const Box &box, const Screen &screen, const Rect &r, float alpha) {
    const std::string path = box.node.string("src");
    if (path.empty()) return;
    const Image image = c.picture(path);
    if (image.texture) {
        c.painter.image(r, box.style.radius, image.texture, with_alpha(tint_of(box, screen), alpha));
        return;
    }
    // a file that did not load must be seen and selectable, not missing without a word
    c.painter.rect(r, 0, with_alpha(0x30FFFFFFu, alpha));
    c.painter.border(r, 0, 1, with_alpha(0xFF3D84D8u, alpha));
    c.painter.line(r.x, r.y, r.x + r.w, r.y + r.h, 1, with_alpha(0x803D84D8u, alpha));
}

void draw_surface(Canvas &c, const Box &box, const Rect &r, float alpha) {
    const Style &s = box.style;
    c.painter.shadow(r, s.radius, s.shadow_y, s.shadow_blur, with_alpha(s.shadow_color, alpha * (s.shadow_color >> 24) / 255.0f));
    c.painter.fill(r, s.radius, s.background, alpha);
    c.painter.border(r, s.radius, s.border, with_alpha(s.border_color, alpha * (s.border_color >> 24) / 255.0f));
}

// room for "100 %" plus the half knob that stands past the end of the track
constexpr float VALUE_EMS = 4.2f;

void draw_control(Canvas &c, const Box &box, const Rect &r, float alpha) {
    const Style &s = box.style;
    const Rect room{ r.x + r.w - s.padding[1] - s.border - s.control_width, r.y, s.control_width, r.h };
    const float middle = r.y + r.h * 0.5f;
    const uint32_t ink = with_alpha(s.color, alpha), accent = with_alpha(s.accent, alpha);
    const uint32_t groove = with_alpha(0xFF000000u, alpha * 0.45f);
    const Face &face = c.face(s, s.font_size * 0.9f);
    const float value_width = FontBook::width(face, box.value_text.data(), box.value_text.size());
    const float text_y = middle - face.size * 0.6f;
    if (box.kind == Kind::SLIDER) {
        const double low = box.node.number("min", 0), high = box.node.number("max", 1);
        const float at = high > low ? (float)((box.node.number("value", low) - low) / (high - low)) : 0;
        const float t = std::max(0.0f, std::min(1.0f, at)), space = face.size * VALUE_EMS;
        const Rect track{ room.x, middle - 4, room.w - space, 8 };
        c.painter.rect(track, 4, groove);
        c.painter.rect({ track.x, track.y, track.w * t, track.h }, 4, accent);
        c.painter.rect({ track.x + track.w * t - 10, middle - 10, 20, 20 }, 10, ink);
        c.painter.text(face, room.x + room.w - value_width, text_y, box.value_text, nullptr, ink, 0, false);
    } else if (box.kind == Kind::TOGGLE) {
        const bool on = box.node.flag("value", false);
        const Rect pill{ room.x + room.w - 64, middle - 16, 64, 32 };
        c.painter.rect(pill, 16, on ? accent : groove);
        c.painter.rect({ pill.x + (on ? 36.0f : 4.0f), middle - 12, 24, 24 }, 12, ink);
        if (!box.value_text.empty())
            c.painter.text(face, pill.x - 14 - value_width, text_y, box.value_text, nullptr, ink, 0, false);
    } else {
        const uint32_t arrow = with_alpha(s.accent, alpha);
        for (int side = 0; side < 2; ++side) {
            const float tip = side ? room.x + room.w - 4 : room.x + 4, back = side ? -10.0f : 10.0f;
            c.painter.line(tip, middle, tip + back, middle - 9, 3, arrow);
            c.painter.line(tip, middle, tip + back, middle + 9, 3, arrow);
        }
        c.painter.text(face, room.x + (room.w - value_width) * 0.5f, text_y, box.value_text, nullptr, ink, 0, false);
    }
}

void draw_box(Canvas &c, const Box &box, const Screen &screen) {
    const float alpha = box.opacity * c.opacity;
    if (!box.visible || alpha <= 0.0f) return;
    Rect r = box.rect;
    r.y += c.rise;
    Rect clip = box.clip;
    // the screen's edge needs no moving, a scroll area's does
    if (box.parent >= 0) clip.y += c.rise;
    c.painter.clip(clip);
    draw_surface(c, box, r, alpha);
    if (box.kind == Kind::IMAGE || (box.kind == Kind::BUTTON && box.node.get("src")))
        draw_picture(c, box, screen, r, alpha);
    const uint32_t color = box.node.get("tint") && box.kind == Kind::BUTTON ? tint_of(box, screen) : box.style.color;
    const Face &face = c.face(box.style, box.style.font_size);
    for (const TextLine &line : box.lines)
        c.painter.text(face, line.rect.x, line.rect.y + c.rise + (line.rect.h - face.size * 1.16f) * 0.5f,
                       line.words, line.styles.data(), with_alpha(color, alpha * (color >> 24) / 255.0f),
                       with_alpha(box.style.text_shadow, alpha * (box.style.text_shadow >> 24) / 255.0f),
                       box.style.bold);
    if (box.kind == Kind::SLIDER || box.kind == Kind::TOGGLE || box.kind == Kind::CHOICE)
        draw_control(c, box, r, alpha);
    if (box.kind == Kind::PROGRESS) {
        const float t = (float)std::max(0.0, std::min(1.0, box.node.number("value", 0)));
        c.painter.rect({ r.x, r.y, r.w * t, r.h }, box.style.radius, with_alpha(box.style.accent, alpha));
    }
    if (box.kind == Kind::DRAW) {
        Rect inner = r;
        inner.x = std::max(r.x, clip.x);
        inner.y = std::max(r.y, clip.y);
        inner.w = std::min(r.x + r.w, clip.x + clip.w) - inner.x;
        inner.h = std::min(r.y + r.h, clip.y + clip.h) - inner.y;
        c.painter.clip(inner);
        draw_ops(c.painter, c.data.fonts, c.data.host, c.view.scale, box, r, alpha);
    }
}

void draw_tree(Context::Data &data, const Screen &screen, const Tree &tree, float presence,
               std::vector<Batch> &out) {
    if (tree.boxes.empty()) return;
    Painter painter(out, screen.view.scale);
    painter.solid_from(data.fonts.face("", 16, screen.view.scale));
    Canvas canvas{ painter, data, screen.view, presence, tree.boxes[0].style.rise * (1.0f - presence) };
    for (const Box &box : tree.boxes) draw_box(canvas, box, screen);
}

}  // namespace

std::vector<Batch> Context::paint(const std::string &name) const {
    std::vector<Batch> out;
    Data &data = *d;
    const Screen &screen = data.screen(name);
    for (const Leaving &l : data.leaving)
        if (l.tree.screen == name)
            draw_tree(data, screen, l.tree, 1.0f - l.age / l.tree.boxes[0].style.transition, out);
    for (const Tree &tree : data.live) {
        if (tree.screen != name || tree.boxes.empty()) continue;
        const float length = data.settings.reduced_motion ? 0 : tree.boxes[0].style.transition;
        const auto age = data.layer_age.find(tree.screen + "\n" + tree.layer);
        const float t = length <= 0 || age == data.layer_age.end() ? 1.0f : std::min(1.0f, age->second / length);
        // a first still picture must show the menu, not the start of its fade
        draw_tree(data, screen, tree, 0.15f + 0.85f * t * (2.0f - t), out);
    }
    return out;
}

}  // namespace daiui
