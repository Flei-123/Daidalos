// Fonts rasterised at the size they are shown at, one atlas per family, size and display scale.
#ifndef DAI_UIKIT_FONTS_HPP
#define DAI_UIKIT_FONTS_HPP

#include "dai_uikit.h"

#include <map>
#include <tuple>
#include <vector>

namespace daiui {

struct Face {
    dai_font *font = nullptr;       // null: no font on this system, text takes an estimated room
    uint32_t texture = 0;
    float size = 16;
    int index = 0;
};

class FontBook {
public:
    explicit FontBook(const Host &host) : host_(host) {}
    ~FontBook();
    const Face &face(const std::string &family, float size, float scale);
    const Face &at(int index) const { return faces_[(size_t)index]; }
    // Width in layout units, kerning included.
    static float width(const Face &face, const char *utf8, size_t length);

private:
    const Host &host_;
    std::map<std::tuple<std::string, int, int>, int> known_;
    std::vector<Face> faces_;
};

}  // namespace daiui

#endif
