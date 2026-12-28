// Where every box of a tree goes. The library behind it (Clay) is named only in layout_clay.cpp.
#ifndef DAI_UIKIT_LAYOUT_HPP
#define DAI_UIKIT_LAYOUT_HPP

#include "box.hpp"
#include "fonts.hpp"

#include <memory>

namespace daiui {

struct View {
    float width = 0, height = 0;    // layout units
    float scale = 1;                // pixels per unit
};

class Layout {
public:
    Layout();
    ~Layout();
    // Fills rect, lines and content_height of every box. False with the reason when the engine
    // behind it gave up.
    bool run(Tree &tree, const View &view, FontBook &fonts, std::string *error);

private:
    struct Data;
    std::unique_ptr<Data> d;
};

}  // namespace daiui

#endif
