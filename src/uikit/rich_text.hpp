// <b> <u> <s> <color=#rrggbb> in a text: the words without the tags and how each byte looks.
#ifndef DAI_UIKIT_RICH_TEXT_HPP
#define DAI_UIKIT_RICH_TEXT_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace daiui {

enum RichFlag : uint8_t { RICH_BOLD = 1, RICH_UNDERLINE = 2, RICH_STRIKE = 4 };

struct RichStyle {
    uint8_t flags = 0;
    uint32_t color = 0;     // 0: the element's own
    bool operator==(const RichStyle &o) const { return flags == o.flags && color == o.color; }
};

struct RichText {
    std::string words;
    std::vector<RichStyle> styles;
};

RichText parse_rich(const std::string &text);

}  // namespace daiui

#endif
