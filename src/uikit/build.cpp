#include "build.hpp"

#include <cmath>
#include <cstdio>
#include <set>

namespace daiui {
namespace {

struct KindName { const char *name; Kind kind; };
const KindName KINDS[] = {
    { "column", Kind::COLUMN }, { "row", Kind::ROW }, { "box", Kind::BOX }, { "text", Kind::TEXT },
    { "button", Kind::BUTTON }, { "slider", Kind::SLIDER }, { "toggle", Kind::TOGGLE }, { "choice", Kind::CHOICE },
    { "image", Kind::IMAGE }, { "draw", Kind::DRAW }, { "scroll", Kind::SCROLL }, { "spacer", Kind::SPACER },
    { "progress", Kind::PROGRESS },
};

// Everything that is not a style property and not one of these is a typo.
const std::set<std::string> ELEMENT_PROPS = {
    "id", "class", "style", "text", "args", "anchor", "x", "y", "autofocus", "disabled", "visible", "selected",
    "value", "min", "max", "step", "options", "display", "src", "tint", "ops", "modal", "layer", "nav", "role",
    "hover_tint", "press_tint", "focusable",
};

std::string number_text(double v) {
    char out[32];
    std::snprintf(out, sizeof(out), "%g", std::fabs(v - std::round(v)) < 1e-9 ? std::round(v) : v);
    return out;
}

std::vector<std::string> class_names(const Node &node) {
    std::vector<std::string> out;
    for (const char *prop : { "class", "style" }) {
        const std::string all = node.string(prop);
        for (size_t from = 0; from < all.size();) {
            const size_t space = std::min(all.find(' ', from), all.size());
            if (space > from) out.push_back(all.substr(from, space - from));
            from = space + 1;
        }
    }
    return out;
}

bool apply_inline(const Sheet &sheet, const Node &node, Style &style, std::string *error) {
    for (const auto &prop : node.props) {
        if (ELEMENT_PROPS.count(prop.first) || prop.second.type == Value::NIL) continue;
        const Value &v = prop.second;
        const std::string value = v.type == Value::NUMBER ? number_text(v.number)
                                : v.type == Value::BOOL ? (v.boolean ? "true" : "false") : sheet.expand(v.text);
        // camelCase from a script, dashes in a sheet
        std::string name;
        for (char c : prop.first) {
            if (c >= 'A' && c <= 'Z') { name += '-'; name += (char)(c + 32); }
            else name += c;
        }
        if (name == "size") name = "font-size";
        if (!apply_declaration(style, name, value)) {
            *error = "ui." + node.type + ": unknown property or value '" + prop.first + ": " + value + "'";
            return false;
        }
    }
    return true;
}

struct Builder {
    const BuildContext &context;
    Tree &tree;
    std::string *error;
    std::set<std::string> ids;

    std::string words(const Node &node, const std::string &text) const {
        return context.host.text ? context.host.text(text, node.get("args")) : text;
    }

    // What a slider, toggle or choice shows next to its label.
    std::string shown_value(const Node &node, Kind kind) const {
        const std::string display = node.string("display");
        if (!display.empty()) return words(node, display);
        if (kind == Kind::SLIDER) return number_text(node.number("value", 0));
        const Value *options = node.get("options"), *value = node.get("value");
        if (kind != Kind::CHOICE || !options || !value) return std::string();
        const int at = value->type == Value::NUMBER ? (int)value->number : -1;
        if (at >= 0 && at < (int)options->list.size()) return words(node, options->list[(size_t)at].text);
        return words(node, value->text);
    }

    bool add(const Node &node, int parent, const Style &inherited) {
        if (!node.flag("visible", true)) return true;
        Box box;
        bool known = false;
        for (const KindName &k : KINDS)
            if (node.type == k.name) { box.kind = k.kind; known = true; }
        if (!known) { *error = "ui: unknown element '" + node.type + "'"; return false; }
        box.id = node.string("id");
        box.role = node.string("role", node.type);
        if (box.id.empty() && (is_control(box.kind) || box.kind == Kind::SCROLL || parent < 0)) {
            *error = "ui." + node.type + ": needs an id (" + (parent < 0 ? "every root does" : "it keeps state") + ")";
            return false;
        }
        if (!box.id.empty() && !ids.insert(box.id).second) {
            *error = "ui: id '" + box.id + "' is used twice";
            return false;
        }
        box.parent = parent;
        box.node.type = node.type;
        box.node.props = node.props;
        box.disabled = node.flag("disabled", false) || (parent >= 0 && tree.boxes[(size_t)parent].disabled);
        box.focusable = is_control(box.kind) && !box.disabled && node.flag("focusable", true);
        unsigned states = box.id.empty() || !context.states ? 0 : context.states(box.id);
        if (box.disabled) states = DISABLED;
        if (node.flag("selected", false)) states |= SELECTED;
        box.style = context.sheet.resolve(node.type, box.id, class_names(node), states, inherited);
        if (!apply_inline(context.sheet, node, box.style, error)) return false;
        box.style.font_size *= context.settings.text_scale;
        const std::string text = node.string("text");
        if (!text.empty()) box.text = parse_rich(words(node, text));
        box.value_text = shown_value(node, box.kind);

        const int at = (int)tree.boxes.size();
        tree.boxes.push_back(std::move(box));
        if (parent >= 0) tree.boxes[(size_t)parent].children.push_back(at);
        // children inherit the size before the player's text scale, or it would apply once per level
        Style passed = tree.boxes[(size_t)at].style;
        passed.font_size /= context.settings.text_scale;
        for (const Node &child : node.children)
            if (!add(child, at, passed)) return false;
        return true;
    }
};

}  // namespace

bool build_tree(const BuildContext &context, const Node &root, Tree *out, std::string *error) {
    out->boxes.clear();
    out->layer = root.string("id");
    out->modal = root.flag("modal", false);
    out->z = (int)root.number("layer", 0);
    Builder builder{ context, *out, error, {} };
    const Style base = context.sheet.resolve("root", "", {}, 0, Style());
    return builder.add(root, -1, base);
}

}  // namespace daiui
