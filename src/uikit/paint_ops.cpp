#include "paint_ops.hpp"

#include <algorithm>

namespace daiui {
namespace {

struct Op {
    Painter &painter;
    FontBook &fonts;
    const Host &host;
    float scale, alpha;
    Rect area;
    const std::vector<Value> &args;

    float number(size_t i, float fallback = 0) const {
        return i < args.size() && args[i].type == Value::NUMBER ? (float)args[i].number : fallback;
    }
    std::string string(size_t i) const { return i < args.size() ? args[i].text : std::string(); }
    uint32_t color(size_t i) const {
        uint32_t c = 0xFFFFFFFFu;
        if (i < args.size() && args[i].type == Value::NUMBER) c = (uint32_t)args[i].number;
        else if (i < args.size()) parse_color(args[i].text, &c);
        return with_alpha(c, alpha * (float)(c >> 24) / 255.0f);
    }
    Rect rect() const { return { area.x + number(1), area.y + number(2), number(3), number(4) }; }
};

void op_rect(const Op &o) { o.painter.rect(o.rect(), o.number(6), o.color(5)); }
void op_gradient(const Op &o) {
    o.painter.fill(o.rect(), o.number(7), Fill{ o.color(5), o.color(6), 180 }, 1);
}
void op_line(const Op &o) {
    o.painter.line(o.area.x + o.number(1), o.area.y + o.number(2), o.area.x + o.number(3), o.area.y + o.number(4),
                   o.number(5, 1), o.color(6));
}
void op_circle(const Op &o) {
    const float r = o.number(3);
    o.painter.rect({ o.area.x + o.number(1) - r, o.area.y + o.number(2) - r, 2 * r, 2 * r }, r, o.color(4));
}
void op_image(const Op &o) {
    const Image image = o.host.image ? o.host.image(o.string(5)) : Image{};
    if (image.texture)
        o.painter.image(o.rect(), 0, image.texture, o.args.size() > 6 ? o.color(6) : with_alpha(0xFFFFFFFFu, o.alpha));
}
// ["text", x, y, words, size, colour, "left"|"center"|"right"]
void op_text(const Op &o) {
    const std::string words = o.host.text ? o.host.text(o.string(3), nullptr) : o.string(3);
    const Face &face = o.fonts.face("", o.number(4, 24), o.scale);
    const float width = FontBook::width(face, words.data(), words.size());
    const std::string align = o.string(6);
    const float x = o.area.x + o.number(1) - (align == "center" ? width * 0.5f : align == "right" ? width : 0);
    o.painter.text(face, x, o.area.y + o.number(2), words, nullptr, o.color(5), with_alpha(0xB0000000u, o.alpha), false);
}

const struct { const char *name; void (*run)(const Op &); } OPS[] = {
    { "rect", op_rect }, { "gradient", op_gradient }, { "line", op_line }, { "circle", op_circle },
    { "image", op_image }, { "text", op_text },
};

}  // namespace

void draw_ops(Painter &painter, FontBook &fonts, const Host &host, float scale, const Box &box, const Rect &area,
              float alpha) {
    const Value *ops = box.node.get("ops");
    if (!ops) return;
    for (const Value &entry : ops->list) {
        if (entry.list.empty()) continue;
        for (const auto &op : OPS)
            if (entry.list[0].text == op.name)
                op.run(Op{ painter, fonts, host, scale, alpha, area, entry.list });
    }
}

}  // namespace daiui
