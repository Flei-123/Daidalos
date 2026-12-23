// Markup and line wrapping for HUD labels.
#include "hud_internal.hpp"

#include <cstring>

// ---- rich text -------------------------------------------------------
// The spelling people already type, Unity's: <b>, <u>, <s>, <color=#RRGGBB>
// and <br>. Anything that is not one of those is left EXACTLY as it was
// typed - "<3" is a heart, "a < b" is a comparison, and a parser that eats
// them is a parser people switch off.
//
// There is no <i>. Slanting a glyph needs a slanted glyph and the atlas holds
// one shape per character; the honest answer is an italic .ttf in the Font
// field. <i> is accepted and does nothing rather than silently printing
// "<i>" in the middle of a sentence.
namespace {

// #RGB, #RRGGBB, #RRGGBBAA or one of the names everybody tries first.
// 0 means "not a colour" - the label's own is kept.
static uint32_t parse_colour(const char *v) {
    while (*v == ' ' || *v == '"' || *v == '\'') ++v;
    if (*v == '#') {
        ++v;
        uint32_t val = 0;
        int n = 0;
        for (; n < 8; ++n) {
            char c = v[n];
            int d;
            if (c >= '0' && c <= '9')      d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else break;
            val = (val << 4) | (uint32_t)d;
        }
        uint32_t r8 = 0, g8 = 0, b8 = 0, a8 = 255;
        if (n == 3) {
            r8 = ((val >> 8) & 0xF) * 17; g8 = ((val >> 4) & 0xF) * 17; b8 = (val & 0xF) * 17;
        } else if (n == 6) {
            r8 = (val >> 16) & 0xFF; g8 = (val >> 8) & 0xFF; b8 = val & 0xFF;
        } else if (n == 8) {
            r8 = (val >> 24) & 0xFF; g8 = (val >> 16) & 0xFF; b8 = (val >> 8) & 0xFF; a8 = val & 0xFF;
        } else {
            return 0;
        }
        return (a8 << 24) | (b8 << 16) | (g8 << 8) | r8;
    }
    struct Named { const char *name; uint32_t argb; };
    static const Named NAMES[] = {
        { "red", 0xFF0000FFu }, { "green", 0xFF00FF00u }, { "blue", 0xFFFF0000u },
        { "white", 0xFFFFFFFFu }, { "black", 0xFF000000u }, { "yellow", 0xFF00FFFFu },
        { "cyan", 0xFFFFFF00u }, { "magenta", 0xFFFF00FFu }, { "orange", 0xFF00A5FFu },
        { "grey", 0xFF808080u }, { "gray", 0xFF808080u },
    };
    for (const Named &nm : NAMES) {
        size_t l = std::strlen(nm.name);
        if (std::strncmp(v, nm.name, l) == 0 && (v[l] == 0 || v[l] == ' ' || v[l] == '"'))
            return nm.argb;
    }
    return 0;
}

}  // namespace

namespace daihud {

// The words with the tags taken out, plus one style per remaining character.
// Per CHARACTER and not per run, because the wrap happens afterwards and a
// run that a line break falls inside has to survive being cut in two.
void parse_rich(const char *src, std::string &plain, std::vector<Style> &out) {
    plain.clear();
    out.clear();
    uint8_t f = 0;
    uint32_t col = 0;
    std::vector<uint32_t> stack;
    for (size_t i = 0; src[i]; ) {
        if (src[i] == '<') {
            size_t j = i + 1;
            while (src[j] && src[j] != '>' && j - i < 48) ++j;
            if (src[j] == '>') {
                std::string low;
                for (size_t q = i + 1; q < j; ++q) {
                    char c = src[q];
                    low += (char)((c >= 'A' && c <= 'Z') ? c + 32 : c);
                }
                bool known = true;
                if      (low == "b")  f |= STYLE_BOLD;
                else if (low == "/b") f = (uint8_t)(f & ~STYLE_BOLD);
                else if (low == "u")  f |= STYLE_UNDERLINE;
                else if (low == "/u") f = (uint8_t)(f & ~STYLE_UNDERLINE);
                else if (low == "s" || low == "strike")   f |= STYLE_STRIKE;
                else if (low == "/s" || low == "/strike") f = (uint8_t)(f & ~STYLE_STRIKE);
                else if (low == "i" || low == "/i" || low == "em" || low == "/em") { }
                else if (low == "br" || low == "br/" || low == "/br") {
                    plain += '\n';
                    out.push_back(Style{ f, col });
                } else if (low.compare(0, 6, "color=") == 0) {
                    uint32_t c = parse_colour(low.c_str() + 6);
                    if (c) { stack.push_back(col); col = c; }
                    else known = false;
                } else if (low == "/color") {
                    if (!stack.empty()) { col = stack.back(); stack.pop_back(); }
                    else col = 0;
                } else {
                    known = false;
                }
                if (known) { i = j + 1; continue; }
            }
        }
        plain += src[i];
        out.push_back(Style{ f, col });
        ++i;
    }
}

// Breaks `text` into lines that fit `maxw` at scale `k`. maxw <= 0 means "do
// not wrap" - a score is one line however long the number gets.
void wrap_text(dai_ui *ui, const std::string &text, float maxw, float k,
                     std::vector<std::string> &out) {
    out.clear();
    std::string para;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '\n') {
            if (maxw <= 0.0f) { out.push_back(para); para.clear(); continue; }
            // Greedy wrap at spaces; a word longer than the box is cut rather
            // than allowed to stick out, because sticking out is what a box
            // exists to prevent.
            std::string line;
            size_t pos = 0;
            while (pos <= para.size()) {
                size_t sp = para.find(' ', pos);
                std::string word = para.substr(pos, sp == std::string::npos ? std::string::npos : sp - pos);
                std::string cand = line.empty() ? word : line + " " + word;
                if (dai_ui_text_width(ui, cand.c_str()) * k <= maxw || line.empty()) {
                    line = cand;
                } else {
                    out.push_back(line);
                    line = word;
                }
                if (sp == std::string::npos) break;
                pos = sp + 1;
            }
            out.push_back(line);
            para.clear();
            continue;
        }
        para += text[i];
    }
}

}  // namespace daihud
