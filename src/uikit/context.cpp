// One frame: declare, lay out, move the animations, keep focus somewhere sensible.
#include "build.hpp"
#include "context.hpp"
#include "painter.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daiui {
namespace {

// Design sizes are for a picture this high; smaller than the floor, text stops being readable.
constexpr float DESIGN_HEIGHT = 1080.0f, SMALLEST_SCALE = 2.0f / 3.0f;

const char *const BUILT_IN_STYLE =
#include "default_style.inl"
;

std::string layer_key(const Tree &tree) { return tree.screen + "\n" + tree.layer; }

void clip_and_check(Tree &tree, const View &view, FontBook &fonts) {
    const Rect screen{ 0, 0, view.width, view.height };
    for (Box &box : tree.boxes) {
        const Box *parent = box.parent < 0 ? nullptr : &tree.boxes[(size_t)box.parent];
        box.clip = parent ? parent->clip : screen;
        box.visible = !parent || parent->visible;
        box.opacity = box.style.opacity * (parent ? parent->opacity : 1.0f);
        if (parent && parent->kind == Kind::SCROLL) {
            const Rect &a = parent->clip, &b = parent->rect;
            box.clip.x = std::max(a.x, b.x);
            box.clip.y = std::max(a.y, b.y);
            box.clip.w = std::max(0.0f, std::min(a.x + a.w, b.x + b.w) - box.clip.x);
            box.clip.h = std::max(0.0f, std::min(a.y + a.h, b.y + b.h) - box.clip.y);
        }
        const Rect &r = box.rect;
        box.visible = box.visible && box.opacity > 0.01f && intersects(r, box.clip);
        const bool out_of_screen = r.x < -1 || r.y < -1 || r.x + r.w > view.width + 1 || r.y + r.h > view.height + 1;
        bool scrolled = false;
        for (int at = box.parent; at >= 0; at = tree.boxes[(size_t)at].parent)
            scrolled = scrolled || tree.boxes[(size_t)at].kind == Kind::SCROLL;
        box.clipped = out_of_screen && !scrolled;
        const Face &face = fonts.face(box.style.font, box.style.font_size, view.scale);
        for (const TextLine &line : box.lines) {
            const float width = FontBook::width(face, line.words.data(), line.words.size());
            if (width > r.w + 1 || line.rect.y + line.rect.h > r.y + r.h + face.size * 0.3f) box.clipped = true;
        }
    }
}

}  // namespace

bool intersects(const Rect &a, const Rect &b) {
    return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

Screen &Context::Data::screen(const std::string &name) {
    Screen &s = screens[name];
    if (s.px_width <= 0) {
        s.px_width = 1920;
        s.px_height = DESIGN_HEIGHT;
        s.view = { 1920, DESIGN_HEIGHT, 1 };
    }
    return s;
}

Box *Context::Data::find(const std::string &id, Tree **tree) {
    for (auto t = live.rbegin(); t != live.rend(); ++t)
        for (Box &box : t->boxes)
            if (box.id == id) {
                if (tree) *tree = &*t;
                return &box;
            }
    return nullptr;
}

std::vector<Tree *> Context::Data::reachable(const std::string &name) {
    std::vector<Tree *> out;
    for (Tree &tree : live) {
        if (tree.screen != name) continue;
        if (tree.modal) out.clear();
        out.push_back(&tree);
    }
    return out;
}

void Context::Data::set_focus(const std::string &name, const std::string &id) {
    screen(name).focus = id;
    Tree *tree = nullptr;
    Box *box = find(id, &tree);
    if (!box) return;
    layer_focus[layer_key(*tree)] = id;
    // a list follows the focus
    for (int at = box->parent; at >= 0; at = tree->boxes[(size_t)at].parent) {
        Box &scroller = tree->boxes[(size_t)at];
        if (scroller.kind != Kind::SCROLL) continue;
        float &scroll = memory[scroller.id].scroll;
        const float above = scroller.rect.y - box->rect.y;
        const float below = box->rect.y + box->rect.h - (scroller.rect.y + scroller.rect.h);
        if (above > 0) scroll = std::max(0.0f, scroll - above);
        else if (below > 0) scroll += below;
    }
}

Context::Context(Host host) : d(new Data(std::move(host))) { reset_style(); }
Context::~Context() = default;

bool Context::add_style(const std::string &sheet, std::string *error) { return d->sheet.add(sheet, error); }

void Context::reset_style() {
    d->sheet.clear();
    std::string error;
    d->sheet.add(BUILT_IN_STYLE, &error);
}

Settings &Context::settings() { return d->settings; }

static void arrange(Context::Data &data, Tree &tree) {
    const Screen &screen = data.screen(tree.screen);
    for (Box &box : tree.boxes)
        if (box.kind == Kind::SCROLL) box.scroll = data.memory[box.id].scroll;
    std::string error;
    if (!data.layout.run(tree, screen.view, data.fonts, &error)) std::fprintf(stderr, "%s\n", error.c_str());
    clip_and_check(tree, screen.view, data.fonts);
    for (const Box &box : tree.boxes)
        if (box.kind == Kind::SCROLL) {
            float &scroll = data.memory[box.id].scroll;
            scroll = std::max(0.0f, std::min(scroll, box.content_height - box.rect.h));
        }
}

void Context::set_view(const std::string &name, float width, float height) {
    Screen &s = d->screen(name);
    if (width <= 0 || height <= 0) return;
    // a screen in the scene is authored in its own pixels
    const float scale = name.empty() ? std::max(height / DESIGN_HEIGHT, SMALLEST_SCALE) : 1.0f;
    if (s.px_width == width && s.px_height == height) return;
    s.px_width = width;
    s.px_height = height;
    s.view = { width / scale, height / scale, scale };
    // a picture of another size must not show the old layout
    for (Tree &tree : d->live)
        if (tree.screen == name) arrange(*d, tree);
}

void Context::view_units(const std::string &name, float *width, float *height) const {
    const Screen &s = d->screen(name);
    if (width) *width = s.view.width;
    if (height) *height = s.view.height;
}

bool Context::declare(const Node &root, const std::string &name, std::string *error) {
    Data &data = *d;
    BuildContext context{ data.sheet, data.host, data.settings, [&](const std::string &id) {
        const Screen &s = data.screen(name);
        return (s.focus == id ? (unsigned)FOCUS : 0u) | (s.hover == id ? (unsigned)HOVER : 0u) |
               (s.press == id ? (unsigned)ACTIVE : 0u);
    } };
    Tree tree;
    tree.screen = name;
    std::string why;
    if (!build_tree(context, root, &tree, &why)) {
        if (error) *error = why;
        return false;
    }
    // a layer declared again this frame replaces itself
    for (size_t i = 0; i < data.pending.size(); ++i)
        if (data.pending[i].screen == name && data.pending[i].layer == tree.layer) {
            for (const Box &box : data.pending[i].boxes) data.pending_ids.erase(box.id);
            data.pending.erase(data.pending.begin() + (long)i);
            break;
        }
    for (const Box &box : tree.boxes)
        if (!box.id.empty() && !data.pending_ids.insert(box.id).second) {
            if (error) *error = "ui: id '" + box.id + "' is used in two roots";
            return false;
        }
    data.pending.push_back(std::move(tree));
    return true;
}

static void animate(Context::Data &data, Tree &tree, float dt_ms) {
    for (Box &box : tree.boxes) {
        if (box.id.empty()) continue;
        Memory &m = data.memory[box.id];
        const float length = data.settings.reduced_motion ? 0 : box.style.transition;
        const float t = !m.seen || length <= 0 ? 1.0f : std::min(1.0f, dt_ms / length * 2.0f);
        m.background = { mix(m.background.from, box.style.background.from, t),
                         mix(m.background.to, box.style.background.to, t), box.style.background.angle };
        m.border = mix(m.border, box.style.border_color, t);
        m.seen = true;
        box.style.background = m.background;
        box.style.border_color = m.border;
    }
}

// New layers fade and rise in; the ones that vanished fade out, out of reach of any input.
static void enter_and_leave(Context::Data &data, float dt_ms) {
    std::map<std::string, float> ages;
    for (Tree &tree : data.live) {
        const std::string key = layer_key(tree);
        const auto known = data.layer_age.find(key);
        ages[key] = known == data.layer_age.end() ? 0.0f : known->second + dt_ms;
    }
    for (Leaving &l : data.leaving) l.age += dt_ms;
    data.layer_age = std::move(ages);
    auto gone = [&](const Leaving &l) {
        return l.age >= l.tree.boxes[0].style.transition || data.layer_age.count(layer_key(l.tree));
    };
    data.leaving.erase(std::remove_if(data.leaving.begin(), data.leaving.end(), gone), data.leaving.end());
}

static void keep_focus(Context::Data &data, const std::string &name) {
    Screen &screen = data.screen(name);
    const std::vector<Tree *> trees = data.reachable(name);
    for (Tree *tree : trees)
        for (const Box &box : tree->boxes)
            if (box.focusable && box.id == screen.focus) return;
    for (auto t = trees.rbegin(); t != trees.rend(); ++t) {
        const std::string remembered = data.layer_focus[layer_key(**t)];
        const Box *first = nullptr, *wanted = nullptr, *automatic = nullptr;
        for (const Box &box : (*t)->boxes) {
            if (!box.focusable) continue;
            if (!first) first = &box;
            if (box.id == remembered) wanted = &box;
            if (box.node.flag("autofocus", false)) automatic = &box;
        }
        const Box *chosen = wanted ? wanted : automatic ? automatic : first;
        if (chosen) { data.set_focus(name, chosen->id); return; }
    }
    screen.focus.clear();
}

void Context::commit(double dt) {
    Data &data = *d;
    const float dt_ms = (float)(dt * 1000.0);
    for (Tree &old : data.live) {
        bool stays = false;
        for (const Tree &t : data.pending) stays = stays || layer_key(t) == layer_key(old);
        if (!stays && !old.boxes.empty() && old.boxes[0].style.transition > 0 && !data.settings.reduced_motion)
            data.leaving.push_back({ old, 0 });
    }
    data.live = std::move(data.pending);
    data.pending.clear();
    data.pending_ids.clear();
    std::stable_sort(data.live.begin(), data.live.end(), [](const Tree &a, const Tree &b) { return a.z < b.z; });
    std::set<std::string> screens;
    for (Tree &tree : data.live) {
        arrange(data, tree);
        animate(data, tree, dt_ms);
        screens.insert(tree.screen);
    }
    enter_and_leave(data, dt_ms);
    for (auto &s : data.screens) keep_focus(data, s.first);
}

std::string Context::focused(const std::string &name) const { return d->screen(name).focus; }

bool Context::focus(const std::string &id) {
    Tree *tree = nullptr;
    const Box *box = d->find(id, &tree);
    if (!box || !box->focusable) return false;
    d->set_focus(tree->screen, id);
    return true;
}

void Context::forget_focus(const std::string &layer) {
    for (auto &s : d->screens) {
        d->layer_focus.erase(s.first + "\n" + layer);
        Tree *tree = nullptr;
        if (d->find(s.second.focus, &tree) && tree->layer == layer) s.second.focus.clear();
    }
}

float Context::text_width(const std::string &text, float size) {
    return FontBook::width(d->fonts.face("", size, d->screen("").view.scale), text.data(), text.size());
}

Image Context::image(const std::string &path) const { return d->host.image ? d->host.image(path) : Image{}; }

std::string Context::words(const std::string &text, const Value *args) const {
    return d->host.text ? d->host.text(text, args) : text;
}

void Context::clear() {
    d->pending.clear();
    d->pending_ids.clear();
    d->live.clear();
    d->leaving.clear();
    d->memory.clear();
    d->layer_focus.clear();
    d->layer_age.clear();
    for (auto &s : d->screens) {
        s.second.focus.clear();
        s.second.hover.clear();
        s.second.press.clear();
    }
}

void Context::start_over() {
    clear();
    d->screens.clear();
    d->settings = Settings();
    reset_style();
}

std::string Context::missing_glyphs(const std::string &utf8) {
    const Face &face = d->fonts.face("", 16, 1);
    std::string out;
    for (uint32_t at = 0, from = 0; face.font && at < utf8.size(); from = at) {
        const uint32_t code = dai_utf8_next(utf8.c_str(), &at);
        if (code > ' ' && !dai_font_glyph(face.font, code)) out += utf8.substr(from, at - from);
    }
    return out;
}

}  // namespace daiui
