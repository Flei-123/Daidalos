// Pointer, keys and gamepad on the last layout, turned into actions.
#include "context.hpp"

#include <algorithm>
#include <cmath>

namespace daiui {
namespace {

struct Hit { Tree *tree = nullptr; Box *box = nullptr; };

// The frontmost thing under a point that the player can see: a control, or a surface that hides what is below.
Hit hit_at(const std::vector<Tree *> &trees, float x, float y) {
    for (auto t = trees.rbegin(); t != trees.rend(); ++t)
        for (size_t i = (*t)->boxes.size(); i-- > 0;) {
            Box &box = (*t)->boxes[i];
            if (!box.visible || !box.rect.contains(x, y) || !box.clip.contains(x, y)) continue;
            if (is_control(box.kind) || box.style.background.visible()) return { *t, &box };
        }
    return {};
}

// The control a box belongs to, itself or above it.
Box *control_of(Tree &tree, Box *box) {
    while (box && !is_control(box->kind)) box = box->parent < 0 ? nullptr : &tree.boxes[(size_t)box->parent];
    return box;
}

Action make(const Tree &tree, const std::string &id, const char *kind, Value value = Value()) {
    return { tree.layer, id, kind, std::move(value) };
}

int option_count(const Box &box) {
    const Value *options = box.node.get("options");
    return options ? (int)options->list.size() : 0;
}

bool turned_choice(const Tree &tree, const Box &box, int by, Action *out) {
    const int n = option_count(box);
    if (!n) return false;
    const Value *value = box.node.get("value");
    const bool by_name = value && value->type == Value::STRING;
    int at = 0;
    for (int i = 0; i < n; ++i)
        if (by_name ? box.node.get("options")->list[(size_t)i].text == value->text : value && (int)value->number == i)
            at = i;
    at = (at + by + n) % n;
    *out = make(tree, box.id, "change", by_name ? box.node.get("options")->list[(size_t)at] : Value((double)at));
    return true;
}

double stepped(const Box &box, double raw) {
    const double low = box.node.number("min", 0), high = box.node.number("max", 1);
    const double step = box.node.number("step", (high - low) / 10);
    const double v = step > 0 ? low + std::round((raw - low) / step) * step : raw;
    // rounding keeps 0.1 steps from turning into 0.7000000001 in a saved setting
    return std::round(std::max(low, std::min(high, v)) * 1e6) / 1e6;
}

// left/right and the two halves of a choice
bool adjust(const Tree &tree, const Box &box, int by, Action *out) {
    if (box.kind == Kind::CHOICE) return turned_choice(tree, box, by, out);
    if (box.kind != Kind::SLIDER) return false;
    const double low = box.node.number("min", 0), high = box.node.number("max", 1);
    const double now = box.node.number("value", low);
    const double next = stepped(box, now + by * box.node.number("step", (high - low) / 10));
    if (next == now) return false;
    *out = make(tree, box.id, "change", Value(next));
    return true;
}

bool activate(const Tree &tree, const Box &box, Action *out) {
    if (box.kind == Kind::CHOICE) return turned_choice(tree, box, 1, out);
    if (box.kind == Kind::SLIDER) return false;
    if (box.kind == Kind::TOGGLE) *out = make(tree, box.id, "change", Value(!box.node.flag("value", false)));
    else *out = make(tree, box.id, "click");
    return true;
}

bool slide_to(const Tree &tree, const Box &box, float x, Action *out) {
    const float left = box.rect.x + box.rect.w - box.style.padding[1] - box.style.control_width;
    const double low = box.node.number("min", 0), high = box.node.number("max", 1);
    const double next = stepped(box, low + (high - low) * (x - left) / box.style.control_width);
    if (next == box.node.number("value", low)) return false;
    *out = make(tree, box.id, "change", Value(next));
    return true;
}

void pointer(Context::Data &data, const std::string &name, const Input &in, std::vector<Action> &out) {
    Screen &screen = data.screen(name);
    const float x = in.x / screen.view.scale, y = in.y / screen.view.scale;
    const bool moved = x != screen.pointer_x || y != screen.pointer_y;
    const bool pressed = in.down && !screen.was_down, released = !in.down && screen.was_down;
    screen.pointer_x = x;
    screen.pointer_y = y;
    screen.was_down = in.down;
    Hit hit = hit_at(data.reachable(name), x, y);
    Box *control = hit.box ? control_of(*hit.tree, hit.box) : nullptr;
    if (control && control->disabled) control = nullptr;
    screen.hover = control ? control->id : std::string();
    if (control && (moved || pressed)) data.set_focus(name, control->id);
    if (in.wheel != 0 && hit.box)
        for (int at = (int)(hit.box - hit.tree->boxes.data()); at >= 0; at = hit.tree->boxes[(size_t)at].parent)
            if (hit.tree->boxes[(size_t)at].kind == Kind::SCROLL) {
                float &scroll = data.memory[hit.tree->boxes[(size_t)at].id].scroll;
                scroll = std::max(0.0f, scroll - in.wheel * 60);
                break;
            }
    if (pressed) screen.press = screen.hover;
    Tree *tree = nullptr;
    Box *held = screen.press.empty() ? nullptr : data.find(screen.press, &tree);
    Action action;
    if (held && in.down && held->kind == Kind::SLIDER && slide_to(*tree, *held, x, &action)) out.push_back(action);
    if (!released) return;
    screen.press.clear();
    if (!held || screen.hover != held->id || held->kind == Kind::SLIDER) return;
    const float middle = held->rect.x + held->rect.w - held->style.padding[1] - held->style.control_width * 0.5f;
    const bool done = held->kind == Kind::CHOICE ? turned_choice(*tree, *held, x < middle ? -1 : 1, &action)
                                                 : activate(*tree, *held, &action);
    if (done) out.push_back(action);
}

// The nearest control in a direction; sideways distance counts double. Past the end it wraps around.
std::string neighbour(const std::vector<Tree *> &trees, const Box &from, int dx, int dy) {
    const float cx = from.rect.x + from.rect.w * 0.5f, cy = from.rect.y + from.rect.h * 0.5f;
    const Box *best = nullptr, *around = nullptr;
    float best_score = 1e9f, around_score = 1e9f;
    for (const Tree *tree : trees)
        for (const Box &box : tree->boxes) {
            if (!box.focusable || box.id == from.id) continue;
            const float ox = box.rect.x + box.rect.w * 0.5f - cx, oy = box.rect.y + box.rect.h * 0.5f - cy;
            const float along = ox * dx + oy * dy, across = std::fabs(ox * dy) + std::fabs(oy * dx);
            if (along > 1 && along + 2 * across < best_score) { best = &box; best_score = along + 2 * across; }
            if (along < -1 && along + 2 * across < around_score) { around = &box; around_score = along + 2 * across; }
        }
    return best ? best->id : around ? around->id : std::string();
}

void keys(Context::Data &data, const std::string &name, const Input &in, std::vector<Action> &out) {
    const std::vector<Tree *> trees = data.reachable(name);
    Tree *tree = nullptr;
    Box *box = data.screen(name).focus.empty() ? nullptr : data.find(data.screen(name).focus, &tree);
    Action action;
    if (in.cancel)
        for (auto t = trees.rbegin(); t != trees.rend(); ++t)
            if ((*t)->modal) { out.push_back(make(**t, (*t)->layer, "cancel")); break; }
    if (!box) return;
    if (in.accept && activate(*tree, *box, &action)) out.push_back(action);
    const int dx = (in.right ? 1 : 0) - (in.left ? 1 : 0), dy = (in.down_key ? 1 : 0) - (in.up ? 1 : 0);
    if (dx && (box->kind == Kind::SLIDER || box->kind == Kind::CHOICE)) {
        if (adjust(*tree, *box, dx, &action)) out.push_back(action);
        return;
    }
    if (!dx && !dy) return;
    const char *way = dy < 0 ? "up" : dy > 0 ? "down" : dx < 0 ? "left" : "right";
    std::string next;
    if (const Value *nav = box->node.get("nav"))
        for (const auto &entry : nav->map)
            if (entry.first == way) next = entry.second.text;
    if (next.empty()) next = neighbour(trees, *box, dy ? 0 : dx, dy);
    if (!next.empty()) data.set_focus(name, next);
}

}  // namespace

std::vector<Action> Context::input(const std::string &name, const Input &in) {
    std::vector<Action> out;
    if (in.has_pointer) pointer(*d, name, in, out);
    keys(*d, name, in, out);
    return out;
}

bool Context::click(const std::string &id, Action *action, std::string *error) {
    Tree *tree = nullptr;
    Box *box = d->find(id, &tree);
    auto fail = [&](const std::string &why) {
        if (error) *error = "ui.click '" + id + "': " + why;
        return false;
    };
    if (!box) return fail("no such element");
    if (!is_control(box->kind)) return fail("it is a " + box->role + ", not something to click");
    if (!box->visible) return fail("hidden");
    if (box->disabled) return fail("disabled");
    const float x = box->rect.x + box->rect.w * 0.5f, y = box->rect.y + box->rect.h * 0.5f;
    Hit hit = hit_at(d->reachable(tree->screen), x, y);
    if (!hit.box || control_of(*hit.tree, hit.box) != box)
        return fail("covered by " + (hit.box && !hit.box->id.empty() ? "'" + hit.box->id + "'" : "something else"));
    d->set_focus(tree->screen, id);
    if (!activate(*tree, *box, action)) return fail("a slider takes navigation left/right, not a click");
    return true;
}

}  // namespace daiui
