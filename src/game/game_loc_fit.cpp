// loc.fit's side of the game: the language is switched, and texts are laid out the way they can
// get at their biggest, without a player having to reach the moment that shows them.
#include "game_ui.hpp"

namespace daigame {
namespace {

constexpr double LINE_SIZE = 28 * 1.8;  // kit captions at the largest subtitle setting
constexpr float LARGEST_TEXT = 1.6f;    // the largest text size the settings offer

daiui::Node text_node(const std::string &klass, const std::string &words) {
    daiui::Node node;
    node.type = "text";
    node.props = { { "class", daiui::Value(klass) }, { "text", daiui::Value(words) },
                   { "size", daiui::Value(LINE_SIZE) } };
    return node;
}

bool overflows(daiui::Context &context, const char *block, const char *line, const char *anchor,
               const std::string &words) {
    daiui::Node root;
    root.type = "column";
    root.props = { { "id", daiui::Value("loc-probe") }, { "class", daiui::Value(block) },
                   { "anchor", daiui::Value(anchor) } };
    root.children.push_back(text_node(line, words));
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
        if (overflows(context, "captions", "caption-text", "bottom", entry.second) ||
            overflows(context, "note", "note-text", "center", entry.second))
            out.push_back(entry.first);
    return out;
}

std::string ui_missing_glyphs(const std::string &text) { return game_ui().context->missing_glyphs(text); }

}  // namespace daigame
