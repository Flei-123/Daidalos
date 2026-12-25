// Where every letter of a title stands at one moment, without its motion.
#ifndef DAI_FILM_TITLE_LAYOUT_HPP
#define DAI_FILM_TITLE_LAYOUT_HPP

#include "font_cache.hpp"
#include "title.hpp"

#include <string>
#include <vector>

namespace daifilm {

struct Box {
    float left = 0, top = 0, right = 0, bottom = 0;
    bool empty() const { return right <= left || bottom <= top; }
    bool meets(const Box &o) const { return left < o.right && o.left < right && top < o.bottom && o.top < bottom; }
};

struct Letter {
    uint32_t codepoint = 0;
    float x = 0, baseline = 0;      // of the pen, in pixels of the picture
};

struct Layout {
    float size = 0;                             // font size in pixels
    const dai_font *font = nullptr;             // holds until the cache is asked again
    std::vector<std::vector<Letter>> words;     // in reading order
    std::vector<Box> rows;                      // the ink of every row
    Box block;                                  // all rows
};

// `local` is seconds since the title's start, for values that change.
bool lay_out(const Title &title, double local, int width, int height, FontCache &fonts, Layout *out,
             std::string *error);

}  // namespace daifilm

#endif
