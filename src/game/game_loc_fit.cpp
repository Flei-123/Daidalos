// loc.fit's side of the game: the language is switched, and texts are laid out the way they can
// get at their biggest, without a player having to reach the moment that shows them.
#include "game_ui.hpp"

namespace daigame {
namespace {

constexpr double CAPTION_SIZE = 28 * 1.8;  // kit captions at the largest subtitle setting
constexpr float LARGEST_TEXT = 1.6f;    // the largest text size the settings offer

daiui::Node node_of(const char *type, const char *klass) {
    daiui::Node node;
    node.type = type;
    node.set("class", klass);
    return node;
}

// The two places a long text can end up in, built as kit.captions and kit.note build them.
daiui::Node caption_of(const std::string &words) {
    daiui::Node line = node_of("text", "caption-text");
    line.set("text", words);
    line.set("size", CAPTION_SIZE);
    daiui::Node row = node_of("row", "caption");
    row.children.push_back(line);
    daiui::Node root = node_of("column", "captions");
    root.set("anchor", "bottom");
    root.children.push_back(row);
    return root;
}

daiui::Node note_of(const std::string &words) {
    daiui::Node line = node_of("text", "note-text");
    line.set("text", words);
    daiui::Node root = node_of("column", "note");
    root.set("anchor", "center");
    root.children.push_back(line);
    return root;
}

bool overflows(daiui::Context &context, daiui::Node root) {
    root.set("id", "loc-probe");
    std::string error;
    if (!context.declare(root, "", &error)) return false;
    context.commit(0);
    for (const daiui::Element &e : context.dump())
        if (e.clipped) return true;
    return false;
}

}  // namespace

std::vector<std::string> ui_fit_texts(const std::vector<std::pair<std::string, std::string>> &texts,
                                      int width, int height) {
    GameUi probe;
    daiui::Context context(host_of(probe));
    load_style(context);
    context.settings().text_scale = LARGEST_TEXT;
    context.set_view("", (float)width, (float)height);
    std::vector<std::string> out;
    for (const auto &entry : texts)
        if (overflows(context, caption_of(entry.second)) || overflows(context, note_of(entry.second)))
            out.push_back(entry.first);
    return out;
}

std::string ui_missing_glyphs(const std::string &text) { return game_ui().context->missing_glyphs(text); }

}  // namespace daigame
