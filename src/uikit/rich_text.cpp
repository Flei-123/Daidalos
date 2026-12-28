// The spelling people already type, Unity's. Anything that is not a known tag stays as typed:
// "<3" is a heart and "a < b" a comparison. <i> is accepted and does nothing: a slanted glyph
// needs a slanted font.
#include "rich_text.hpp"
#include "style.hpp"

namespace daiui {
namespace {

// 0: not a colour, the element's own stays.
uint32_t tag_color(std::string v) {
    while (!v.empty() && (v.back() == '"' || v.back() == '\'' || v.back() == ' ')) v.pop_back();
    while (!v.empty() && (v[0] == '"' || v[0] == '\'' || v[0] == ' ')) v.erase(0, 1);
    static const struct { const char *name, *hex; } NAMES[] = {
        { "red", "#ff0000" }, { "green", "#00ff00" }, { "blue", "#0000ff" }, { "white", "#ffffff" },
        { "black", "#000000" }, { "yellow", "#ffff00" }, { "cyan", "#00ffff" }, { "magenta", "#ff00ff" },
        { "orange", "#ffa500" }, { "grey", "#808080" }, { "gray", "#808080" },
    };
    for (const auto &n : NAMES)
        if (v == n.name) v = n.hex;
    uint32_t color = 0;
    return parse_color(v, &color) ? color : 0;
}

// False when `tag` (lower case, without brackets) is none we know.
bool apply_tag(const std::string &tag, RichStyle &now, std::vector<uint32_t> &colors, RichText &out) {
    static const struct { const char *open, *close; uint8_t bit; } FLAGS[] = {
        { "b", "/b", RICH_BOLD }, { "u", "/u", RICH_UNDERLINE }, { "s", "/s", RICH_STRIKE },
        { "strike", "/strike", RICH_STRIKE },
    };
    for (const auto &f : FLAGS) {
        if (tag == f.open) { now.flags |= f.bit; return true; }
        if (tag == f.close) { now.flags = (uint8_t)(now.flags & ~f.bit); return true; }
    }
    if (tag == "i" || tag == "/i" || tag == "em" || tag == "/em") return true;
    if (tag == "br" || tag == "br/" || tag == "/br") {
        out.words += '\n';
        out.styles.push_back(now);
        return true;
    }
    if (tag == "/color") {
        now.color = colors.empty() ? 0 : colors.back();
        if (!colors.empty()) colors.pop_back();
        return true;
    }
    if (tag.compare(0, 6, "color=") != 0) return false;
    const uint32_t color = tag_color(tag.substr(6));
    if (!color) return false;
    colors.push_back(now.color);
    now.color = color;
    return true;
}

}  // namespace

RichText parse_rich(const std::string &text) {
    constexpr size_t LONGEST_TAG = 48;
    RichText out;
    RichStyle now;
    std::vector<uint32_t> colors;
    for (size_t i = 0; i < text.size();) {
        if (text[i] == '<') {
            const size_t end = text.find('>', i + 1);
            if (end != std::string::npos && end - i < LONGEST_TAG) {
                std::string tag = text.substr(i + 1, end - i - 1);
                for (char &c : tag) c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
                if (apply_tag(tag, now, colors, out)) { i = end + 1; continue; }
            }
        }
        out.words += text[i++];
        out.styles.push_back(now);
    }
    return out;
}

}  // namespace daiui
