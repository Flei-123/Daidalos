// A title as data: what one `say` line of a film file means.
#ifndef DAI_FILM_TITLE_HPP
#define DAI_FILM_TITLE_HPP

#include "track.hpp"

#include <string>
#include <vector>

namespace daifilm {

enum class Align { LEFT, CENTER, RIGHT };

// How words arrive and leave. `cut` is at once; rise and blur come with a fade.
struct Motion {
    bool cut = false, rise = false, blur = false;
};

struct TitleStyle {
    std::string font;               // .ttf/.otf relative to the project, "" = the system's UI font
    Align align = Align::CENTER;
    Motion enter, exit;
    double enter_time = 0.25, exit_time = 0.25;
    double pace = 0;                // seconds from one word to the next
    float leading = 1.1f;           // row height in font sizes
    float shadow = 0.6f, soft = 0.14f;      // strength and blur (in font sizes) of the shadow
    float ground = 0;               // how dark the band behind the text gets
    // These may change while the title stands; no keys = the default. Key times
    // count from the title's start.
    Track size;                     // of the picture height, 0.05
    Track x, y;                     // of the picture; x is where `align` holds on, y the middle
    Track tracking;                 // extra space between letters in font sizes
    Track opacity;
    Track color;                    // r,g,b of 0..1, white
};

struct Title {
    double start = 0, end = 0;      // film seconds
    std::vector<std::string> rows;
    TitleStyle style;
    int line = 0;
};

// The value of one of the tracks above at `local` seconds of the title.
float title_value(const Track &track, double local, float fallback);

}  // namespace daifilm

#endif
