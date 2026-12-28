// The look of an element: resolved from a style sheet (a subset of fUi's) and inline properties.
#ifndef DAI_UIKIT_STYLE_HPP
#define DAI_UIKIT_STYLE_HPP

#include "dai_uikit.h"

#include <map>
#include <string>
#include <vector>

namespace daiui {

enum State : unsigned { HOVER = 1, ACTIVE = 2, FOCUS = 4, DISABLED = 8, SELECTED = 16 };

// Colours are 0xAABBGGRR, as the vertices take them.
struct Fill {
    uint32_t from = 0, to = 0;
    float angle = 180.0f;       // CSS: 180 runs downwards
    bool visible() const { return (from >> 24) || (to >> 24); }
};

struct Length {
    enum Mode { AUTO, UNITS, PERCENT, GROW };
    Mode mode = AUTO;
    float value = 0;
};

enum class Align { START, CENTER, END, STRETCH, BETWEEN };

struct Style {
    Fill background;
    uint32_t color = 0xFFFFFFFFu, border_color = 0, shadow_color = 0, text_shadow = 0, accent = 0xFFFFFFFFu;
    float border = 0, radius = 0, gap = 0, opacity = 1, font_size = 24, line_height = 1.25f;
    float padding[4] = { 0, 0, 0, 0 };          // top right bottom left
    float margin[4] = { 0, 0, 0, 0 };
    float shadow_y = 0, shadow_blur = 0, transition = 0, rise = 0;
    float control_width = 260, min_width = 0, max_width = 0, min_height = 0, max_height = 0;
    Length width, height;
    Align justify = Align::START, align = Align::START, text_align = Align::START;
    bool bold = false, wrap = true, horizontal = false, fit = false;
    std::string font;
};

struct Selector {
    std::string kind, id;
    std::vector<std::string> classes;
    unsigned states = 0;
    int specificity() const;
    bool matches(const std::string &kind, const std::string &id, const std::vector<std::string> &classes,
                 unsigned states) const;
};

struct Declaration { std::string property, value; };
struct Rule { Selector selector; std::vector<Declaration> declarations; };

class Sheet {
public:
    // False with "line N: reason" for the first broken rule; the others load.
    bool add(const std::string &text, std::string *error);
    void clear();
    Style resolve(const std::string &kind, const std::string &id, const std::vector<std::string> &classes,
                  unsigned states, const Style &parent) const;
    // Replaces var(--name, fallback).
    std::string expand(const std::string &value) const;

private:
    std::vector<Rule> rules_;
    std::map<std::string, std::string> variables_;
};

// False for a property or value nobody knows.
bool apply_declaration(Style &style, const std::string &property, const std::string &value);
bool parse_color(const std::string &text, uint32_t *out);

}  // namespace daiui

#endif
