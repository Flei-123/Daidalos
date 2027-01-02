// The one UI of a game: a tree of plain data in, layout, focus, animation and triangles out.
// No script engine and no layout library shows through this interface, so another front end
// (fUi, a film tool) can sit behind it. Docs: docs/UI.md, sources: src/uikit/.
#ifndef DAI_UIKIT_H
#define DAI_UIKIT_H

#include "dai_ui.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace daiui {

struct Value {
    enum Type { NIL, BOOL, NUMBER, STRING, LIST, MAP };
    Type type = NIL;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<Value> list;
    std::vector<std::pair<std::string, Value>> map;

    Value() = default;
    Value(bool v) : type(BOOL), boolean(v) {}
    Value(double v) : type(NUMBER), number(v) {}
    Value(const char *v) : type(STRING), text(v) {}
    Value(std::string v) : type(STRING), text(std::move(v)) {}
};

// One element: "column", "row", "box", "text", "button", "slider", "toggle", "choice",
// "image", "draw", "scroll", "spacer", "progress".
struct Node {
    std::string type;
    std::vector<std::pair<std::string, Value>> props;
    std::vector<Node> children;

    const Value *get(const char *name) const;
    double number(const char *name, double fallback) const;
    bool flag(const char *name, bool fallback) const;
    std::string string(const char *name, const std::string &fallback = std::string()) const;
    Node &set(const std::string &name, Value value);
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

struct Image { uint32_t texture = 0; float width = 0, height = 0; };

// What the context asks of whoever runs it. Everything may be left empty.
struct Host {
    // "@key" and its placeholders to the words a player reads.
    std::function<std::string(const std::string &text, const Value *args)> text;
    std::function<Image(const std::string &path)> image;
    // A font atlas as a texture. Without a renderer the layout is the same, only nothing shows.
    std::function<uint32_t(const uint8_t *rgba, uint32_t width, uint32_t height)> texture;
    // The bytes of a font file a style names; empty: the system's UI font.
    std::function<std::string(const std::string &family)> font_file;
};

struct Settings {
    float text_scale = 1.0f;
    bool reduced_motion = false;
};

// Pixels of the screen it is for. The navigation members are true on the frame they happen.
struct Input {
    bool has_pointer = false;
    float x = 0, y = 0;
    bool down = false;
    float wheel = 0;
    bool up = false, down_key = false, left = false, right = false, accept = false, cancel = false;
};

// What a player did. This, not the pointer, is what a replay holds.
struct Action {
    std::string layer;          // id of the root the element belongs to
    std::string id;
    std::string kind;           // "click", "change", "cancel"
    Value value;
};

struct Element {
    std::string id, role, text, layer, screen;
    Rect rect;                  // pixels
    bool visible = true, enabled = true, focused = false, clipped = false;
};

struct Batch {
    uint32_t texture = 0;
    std::vector<dai_ui_vertex> vertices;
};

class Context {
public:
    explicit Context(Host host);
    ~Context();
    Context(const Context &) = delete;
    Context &operator=(const Context &) = delete;

    // Appends rules to the built in style sheet. False with "line: reason"; good rules stay.
    bool add_style(const std::string &sheet, std::string *error);
    void reset_style();
    Settings &settings();

    // The size of a screen in pixels; "" is the player's picture.
    void set_view(const std::string &screen, float width, float height);
    // Layout units per screen: what a script measures in.
    void view_units(const std::string &screen, float *width, float *height) const;

    // One root per layer and frame. False with the reason: no id, or one used twice.
    bool declare(const Node &root, const std::string &screen, std::string *error);
    // Lays out what was declared since the last commit; dt moves the animations.
    void commit(double dt);

    // Acts on the last layout.
    std::vector<Action> input(const std::string &screen, const Input &input);
    // False with the reason when the element is missing, hidden, disabled or covered.
    bool click(const std::string &id, Action *action, std::string *error);
    bool focus(const std::string &id);
    // The next time this root is shown it starts at its autofocus element again.
    void forget_focus(const std::string &layer);
    std::string focused(const std::string &screen) const;

    std::vector<Element> dump() const;
    // The characters of a text the default font cannot show.
    std::string missing_glyphs(const std::string &utf8);
    std::vector<Batch> paint(const std::string &screen) const;
    float text_width(const std::string &text, float size);
    // What Host::text makes of "@key" and its placeholders.
    std::string words(const std::string &text, const Value *args) const;
    void clear();
    // As new, but the rasterised fonts stay: building one costs tens of ms.
    void start_over();
    // The size and texture of a picture the host knows.
    Image image(const std::string &path) const;

    struct Data;        // src/uikit/context.hpp

private:
    std::unique_ptr<Data> d;
};

}  // namespace daiui

#endif
