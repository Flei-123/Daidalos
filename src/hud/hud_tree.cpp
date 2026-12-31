// A component of the document as a root of the UI: its anchor, offset, size and colours.
#include "hud_internal.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>

namespace {

using daiui::Node;
using daiui::Value;

constexpr double EDGE = 8, TEXT_SIZE = 24, PICTURE_SIZE = 64;

const char *const ANCHORS[9] = { "top-left", "top", "top-right", "left", "center", "right",
                                 "bottom-left", "bottom", "bottom-right" };

std::string rgb(const dai_vec3 &v, float shade) {
    auto channel = [&](float x) { return (int)(std::max(0.0f, std::min(1.0f, x * shade)) * 255.0f + 0.5f); };
    char out[8];
    std::snprintf(out, sizeof(out), "#%02x%02x%02x", channel(v.x), channel(v.y), channel(v.z));
    return out;
}

bool unset(const dai_vec3 &v) { return v.x == 0 && v.y == 0 && v.z == 0; }

int place(int anchor) { return std::max(0, std::min(8, anchor)); }

Node rooted(const char *type, dai_node id, const char *part, int anchor, float x, float y) {
    Node n;
    n.type = type;
    n.set("id", "hud:" + std::to_string((unsigned long long)id) + ":" + part);
    n.set("anchor", ANCHORS[place(anchor)]).set("x", (double)x).set("y", (double)y);
    n.set("margin", EDGE).set("layer", -1.0);
    return n;
}

// Without colours of its own a button brightens under the pointer and darkens while held.
void button_tints(Node &n, const dai_node_desc &r, const dai_vec3 &base) {
    n.set("tint", rgb(base, 1));
    n.set("hover_tint", unset(r.button_hover) ? rgb(base, 1.18f) : rgb(r.button_hover, 1));
    n.set("press_tint", unset(r.button_press) ? rgb(base, 0.78f) : rgb(r.button_press, 1));
}

Node picture(const daiui::Image &image, dai_node id, const dai_node_desc &r) {
    Node n = rooted(r.button_on ? "button" : "image", id, "image", r.image_anchor, r.image_x, r.image_y);
    n.set("src", std::string(r.image));
    n.set("width", (double)(r.image_w > 0 ? r.image_w : image.width > 0 ? image.width : PICTURE_SIZE));
    n.set("height", (double)(r.image_h > 0 ? r.image_h : image.height > 0 ? image.height : PICTURE_SIZE));
    const dai_vec3 base = unset(r.image_color) ? dai_vec3{ 1, 1, 1 } : r.image_color;
    n.set("tint", rgb(base, 1));
    if (r.button_on) {
        n.set("class", "bare");
        button_tints(n, r, base);
    }
    return n;
}

Node label(dai_node id, const dai_node_desc &r, const std::string &words) {
    // with a picture the picture is the button; otherwise the words are
    const bool pressable = r.button_on && !(r.image_on && r.image[0]);
    Node n = rooted(pressable ? "button" : "text", id, "text", r.text_anchor, r.text_x, r.text_y);
    n.set("text", words);
    n.set("font-size", (double)(r.text_size > 0 ? r.text_size : TEXT_SIZE));
    n.set("text-shadow", "#000000b0");
    const dai_vec3 base = unset(r.text_color) ? dai_vec3{ 1, 1, 1 } : r.text_color;
    n.set("color", rgb(base, 1));
    const int column = place(r.text_anchor) % 3;
    const int align = r.text_align ? r.text_align - 1 : column;
    n.set("text-align", align == 0 ? "left" : align == 1 ? "center" : "right");
    if (r.text_w > 0) n.set("width", (double)r.text_w);
    if (r.text_h > 0) n.set("height", (double)r.text_h);
    if (r.text_autosize) n.set("text-fit", "shrink");
    if (pressable) {
        n.set("class", "bare");
        button_tints(n, r, base);
    }
    return n;
}

// The screen a node lies on, itself or the nearest above it; DAI_INVALID_NODE: the player's.
dai_node screen_of(const dai_doc *doc, dai_node id, const dai_node_desc &record) {
    for (const dai_node_desc *r = &record; !r->screen;) {
        id = r->parent;
        r = dai_doc_peek(doc, id);
        if (!r) return DAI_INVALID_NODE;
    }
    return id;
}

}  // namespace

void dai_hud_declare(daiui::Context &context, const dai_doc *doc, dai_node screen, const std::string &name,
                     dai_hud_resolve_fn resolve, void *user) {
    if (!doc) return;
    std::vector<dai_node> ids(dai_doc_count(doc));
    const uint32_t count = ids.empty() ? 0 : dai_doc_nodes(doc, ids.data(), (uint32_t)ids.size());
    std::string error;
    for (uint32_t i = 0; i < count; ++i) {
        const dai_node_desc *record = dai_doc_peek(doc, ids[i]);
        if (!record || record->disabled || !(record->image_on || record->text_on)) continue;
        const dai_node_desc &r = *record;
        if (screen_of(doc, ids[i], r) != screen) continue;
        // the picture first, so a label on a panel is on the panel and not behind it
        if (r.image_on && r.image[0] &&
            !context.declare(picture(context.image(r.image), ids[i], r), name, &error))
            std::fprintf(stderr, "hud: %s\n", error.c_str());
        if (!r.text_on) continue;
        const char *resolved = resolve ? resolve(r.text, user) : r.text;
        const std::string words = daihud::expand_vars(ids[i], resolved ? resolved : r.text);
        if (!words.empty() && !context.declare(label(ids[i], r, words), name, &error))
            std::fprintf(stderr, "hud: %s\n", error.c_str());
    }
}
