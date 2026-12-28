// One property and its value onto a Style. Names are fUi's where it has one.
#include "style.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace daiui {
namespace {

std::vector<std::string> words_of(const std::string &text) {
    std::vector<std::string> out;
    std::string current;
    int depth = 0;
    for (char c : text) {
        depth += c == '(' ? 1 : c == ')' ? -1 : 0;
        if ((c == ' ' || c == '\t') && depth == 0) {
            if (!current.empty()) out.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

bool number_of(const std::string &text, float *out) {
    char *end = nullptr;
    const float value = std::strtof(text.c_str(), &end);
    if (end == text.c_str()) return false;
    const std::string unit = end;
    if (!unit.empty() && unit != "px" && unit != "ms" && unit != "deg" && unit != "s") return false;
    *out = unit == "s" ? value * 1000.0f : value;
    return true;
}

bool length_of(const std::string &text, Length *out) {
    if (text == "auto") { *out = Length{}; return true; }
    if (text == "grow") { *out = Length{ Length::GROW, 0 }; return true; }
    if (!text.empty() && text.back() == '%') {
        *out = Length{ Length::PERCENT, std::strtof(text.c_str(), nullptr) / 100.0f };
        return true;
    }
    float v = 0;
    if (!number_of(text, &v)) return false;
    *out = Length{ Length::UNITS, v };
    return true;
}

// CSS order: all | vertical horizontal | top horizontal bottom | top right bottom left.
bool sides_of(const std::string &text, float out[4]) {
    const std::vector<std::string> w = words_of(text);
    float v[4] = { 0, 0, 0, 0 };
    if (w.empty() || w.size() > 4) return false;
    for (size_t i = 0; i < w.size(); ++i)
        if (!number_of(w[i], &v[i])) return false;
    out[0] = v[0];
    out[1] = w.size() > 1 ? v[1] : v[0];
    out[2] = w.size() > 2 ? v[2] : v[0];
    out[3] = w.size() > 3 ? v[3] : out[1];
    return true;
}

bool fill_of(const std::string &text, Fill *out) {
    if (text.compare(0, 16, "linear-gradient(") != 0) {
        Fill f;
        if (!parse_color(text, &f.from)) return false;
        f.to = f.from;
        *out = f;
        return true;
    }
    std::vector<std::string> parts(1);
    int depth = 0;
    for (char c : text.substr(16, text.size() - 17)) {
        depth += c == '(' ? 1 : c == ')' ? -1 : 0;
        if (c == ',' && depth == 0) parts.emplace_back();
        else if (!(c == ' ' && parts.back().empty())) parts.back() += c;
    }
    Fill f;
    size_t first = 0;
    if (parts.size() == 3 && number_of(parts[0], &f.angle)) first = 1;
    if (parts.size() != first + 2 || !parse_color(parts[first], &f.from) || !parse_color(parts[first + 1], &f.to))
        return false;
    *out = f;
    return true;
}

bool align_of(const std::string &text, Align *out) {
    static const struct { const char *name; Align value; } NAMES[] = {
        { "start", Align::START }, { "flex-start", Align::START }, { "left", Align::START },
        { "center", Align::CENTER }, { "end", Align::END }, { "flex-end", Align::END }, { "right", Align::END },
        { "stretch", Align::STRETCH }, { "space-between", Align::BETWEEN },
    };
    for (const auto &n : NAMES)
        if (text == n.name) { *out = n.value; return true; }
    return false;
}

bool shadow_of(const std::string &text, float *y, float *blur, uint32_t *color) {
    if (text == "none") { *y = *blur = 0; *color = 0; return true; }
    const std::vector<std::string> w = words_of(text);
    float x = 0;
    return w.size() == 4 && number_of(w[0], &x) && number_of(w[1], y) && number_of(w[2], blur) &&
           parse_color(w[3], color);
}

struct NumberProperty { const char *name; float Style::*member; };
const NumberProperty NUMBERS[] = {
    { "border-width", &Style::border }, { "border-radius", &Style::radius }, { "gap", &Style::gap },
    { "opacity", &Style::opacity }, { "font-size", &Style::font_size }, { "line-height", &Style::line_height },
    { "transition", &Style::transition }, { "rise", &Style::rise }, { "control-width", &Style::control_width },
    { "min-width", &Style::min_width }, { "max-width", &Style::max_width },
    { "min-height", &Style::min_height }, { "max-height", &Style::max_height },
};
struct ColorProperty { const char *name; uint32_t Style::*member; };
const ColorProperty COLORS[] = {
    { "color", &Style::color }, { "border-color", &Style::border_color },
    { "text-shadow", &Style::text_shadow }, { "accent-color", &Style::accent },
};
struct AlignProperty { const char *name; Align Style::*member; };
const AlignProperty ALIGNS[] = {
    { "justify-content", &Style::justify }, { "align-items", &Style::align }, { "text-align", &Style::text_align },
};

bool apply_box(Style &s, const std::string &p, const std::string &v) {
    if (p == "padding") return sides_of(v, s.padding);
    if (p == "margin") return sides_of(v, s.margin);
    if (p == "padding-x") return number_of(v, &s.padding[1]) && number_of(v, &s.padding[3]);
    if (p == "padding-y") return number_of(v, &s.padding[0]) && number_of(v, &s.padding[2]);
    if (p == "width") return length_of(v, &s.width);
    if (p == "height") return length_of(v, &s.height);
    if (p == "background") return fill_of(v, &s.background);
    if (p == "box-shadow") return shadow_of(v, &s.shadow_y, &s.shadow_blur, &s.shadow_color);
    if (p == "border") {
        const std::vector<std::string> w = words_of(v);
        return w.size() == 2 && number_of(w[0], &s.border) && parse_color(w[1], &s.border_color);
    }
    return false;
}

bool apply_word(Style &s, const std::string &p, const std::string &v) {
    if (p == "font-weight") { s.bold = v == "bold" || std::atoi(v.c_str()) >= 600; return true; }
    if (p == "font-family") { s.font = v; return true; }
    if (p == "white-space") { s.wrap = v != "nowrap"; return true; }
    if (p == "text-fit") { s.fit = v == "shrink"; return true; }
    if (p == "flex-direction") { s.horizontal = v == "row"; return true; }
    return false;
}

}  // namespace

bool parse_color(const std::string &text, uint32_t *out) {
    if (text == "transparent" || text == "none") { *out = 0; return true; }
    if (text == "white") { *out = 0xFFFFFFFFu; return true; }
    if (text == "black") { *out = 0xFF000000u; return true; }
    unsigned r = 0, g = 0, b = 0;
    float alpha = 1.0f;
    if (std::sscanf(text.c_str(), "rgba(%u,%u,%u,%f)", &r, &g, &b, &alpha) == 4 ||
        std::sscanf(text.c_str(), "rgb(%u,%u,%u)", &r, &g, &b) == 3) {
        const unsigned a = (unsigned)(std::max(0.0f, std::min(1.0f, alpha)) * 255.0f + 0.5f);
        *out = (a << 24) | ((b & 255) << 16) | ((g & 255) << 8) | (r & 255);
        return true;
    }
    if (text.empty() || text[0] != '#') return false;
    std::string hex = text.substr(1);
    if (hex.size() == 3) hex = { hex[0], hex[0], hex[1], hex[1], hex[2], hex[2] };
    if (hex.size() == 6) hex += "ff";
    if (hex.size() != 8 || hex.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    const unsigned long v = std::strtoul(hex.c_str(), nullptr, 16);
    *out = (uint32_t)(((v & 255) << 24) | (((v >> 8) & 255) << 16) | (((v >> 16) & 255) << 8) | ((v >> 24) & 255));
    return true;
}

bool apply_declaration(Style &style, const std::string &property, const std::string &value) {
    for (const NumberProperty &n : NUMBERS)
        if (property == n.name) return number_of(value, &(style.*n.member));
    for (const ColorProperty &c : COLORS)
        if (property == c.name) return parse_color(value, &(style.*c.member));
    for (const AlignProperty &a : ALIGNS)
        if (property == a.name) return align_of(value, &(style.*a.member));
    return apply_box(style, property, value) || apply_word(style, property, value);
}

}  // namespace daiui
