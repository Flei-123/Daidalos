// What is where, for whoever cannot look: agents, tests, loc.fit.
#include "context.hpp"

namespace daiui {

std::vector<Element> Context::dump() const {
    std::vector<Element> out;
    for (const Tree &tree : d->live) {
        const Screen &screen = d->screen(tree.screen);
        const float k = screen.view.scale;
        for (const Box &box : tree.boxes) {
            if (box.id.empty() && box.text.words.empty() && box.value_text.empty()) continue;
            Element e;
            e.id = box.id;
            e.role = box.role;
            e.text = box.text.words;
            if (!box.value_text.empty()) e.text += (e.text.empty() ? "" : ": ") + box.value_text;
            e.layer = tree.layer;
            e.screen = tree.screen;
            e.rect = { box.rect.x * k, box.rect.y * k, box.rect.w * k, box.rect.h * k };
            e.visible = box.visible;
            e.enabled = !box.disabled;
            e.focused = !box.id.empty() && screen.focus == box.id;
            e.clipped = box.clipped;
            out.push_back(e);
        }
    }
    return out;
}

}  // namespace daiui
