// Subtitles and labels, drawn by the renderer's overlay pass with a font
// rasterised at the size it is shown in.
#ifndef DAI_FILM_CAPTIONS_HPP
#define DAI_FILM_CAPTIONS_HPP

#include "dai_font.h"
#include "dai_render.h"
#include "dai_ui.h"

#include <map>
#include <string>
#include <vector>

namespace daifilm {

struct TextLine {
    std::string text;
    float size;             // of the picture height
    float height;           // middle of the line, 0 = top
    float color[3];
    float alpha;
};

class Captions {
public:
    Captions() = default;
    Captions(const Captions &) = delete;
    Captions &operator=(const Captions &) = delete;
    ~Captions();

    // Replaces what the next frames show; nothing for an empty list.
    bool show(dai_renderer *renderer, const std::vector<TextLine> &lines, std::string *error);
    // Before the renderer goes away.
    void release();

private:
    struct Face {
        dai_font *font = nullptr;
        dai_texture atlas = 0;
        dai_ui *ui = nullptr;
    };
    Face *face(int pixels, std::string *error);

    dai_renderer *renderer_ = nullptr;
    std::map<int, Face> faces_;
};

}  // namespace daifilm

#endif
