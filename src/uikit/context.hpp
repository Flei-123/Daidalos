// The state behind daiui::Context, shared by context.cpp, input.cpp, paint.cpp and dump.cpp.
#ifndef DAI_UIKIT_CONTEXT_HPP
#define DAI_UIKIT_CONTEXT_HPP

#include "box.hpp"
#include "fonts.hpp"
#include "layout.hpp"

#include <map>
#include <set>

namespace daiui {

// What an element keeps between frames, by its id.
struct Memory {
    float scroll = 0;
    Fill background;
    uint32_t border = 0;
    bool seen = false;
};

struct Leaving { Tree tree; float age = 0; };

struct Screen {
    View view;
    float px_width = 0, px_height = 0;
    std::string focus, hover, press;        // element ids
    float pointer_x = -1, pointer_y = -1;
    bool was_down = false;
};

struct Context::Data {
    explicit Data(Host h) : host(std::move(h)), fonts(host) {}
    Host host;
    Sheet sheet;
    Settings settings;
    FontBook fonts;
    Layout layout;
    std::map<std::string, Screen> screens;
    std::vector<Tree> pending, live;                // live is sorted back to front
    std::vector<Leaving> leaving;
    std::map<std::string, Memory> memory;
    std::map<std::string, std::string> layer_focus;
    std::map<std::string, float> layer_age;         // screen + layer
    std::set<std::string> pending_ids;

    Screen &screen(const std::string &name);
    // The box with this id in the last layout, or null.
    Box *find(const std::string &id, Tree **tree);
    // Trees of a screen that take input: everything from the topmost modal one up.
    std::vector<Tree *> reachable(const std::string &screen);
    void set_focus(const std::string &screen, const std::string &id);
};

bool intersects(const Rect &a, const Rect &b);

}  // namespace daiui

#endif
