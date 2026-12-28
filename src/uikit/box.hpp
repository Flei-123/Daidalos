// The element tree of one frame: what layout fills in, painting and input read.
#ifndef DAI_UIKIT_BOX_HPP
#define DAI_UIKIT_BOX_HPP

#include "dai_uikit.h"
#include "rich_text.hpp"
#include "style.hpp"

#include <string>
#include <vector>

namespace daiui {

enum class Kind { COLUMN, ROW, BOX, TEXT, BUTTON, SLIDER, TOGGLE, CHOICE, IMAGE, DRAW, SCROLL, SPACER, PROGRESS };

struct TextLine {
    std::string words;
    std::vector<RichStyle> styles;      // one per byte of `words`
    Rect rect;
};

struct Box {
    Kind kind = Kind::BOX;
    std::string id, role;               // id is empty for elements a script did not name
    Node node;                          // without its children
    int parent = -1;
    std::vector<int> children;
    Style style;
    RichText text;                      // label of a control, words of a text
    std::string value_text;             // what a slider, toggle or choice shows
    bool disabled = false, focusable = false;
    // filled by the layout, in layout units
    Rect rect, clip;
    std::vector<TextLine> lines;
    float content_height = 0, scroll = 0, opacity = 1;
    bool clipped = false, visible = true;
};

// One root and everything below it; boxes[0] is the root.
struct Tree {
    std::string layer, screen;
    std::vector<Box> boxes;
    bool modal = false;
    int z = 0;
};

inline bool is_control(Kind k) {
    return k == Kind::BUTTON || k == Kind::SLIDER || k == Kind::TOGGLE || k == Kind::CHOICE;
}

}  // namespace daiui

#endif
