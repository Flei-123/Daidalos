// Draws the titles onto a finished picture: after tone mapping, grade and motion
// blur, at the picture's own size, so letters stay sharp.
#ifndef DAI_FILM_TITLE_PAINT_HPP
#define DAI_FILM_TITLE_PAINT_HPP

#include "film.hpp"
#include "layout.hpp"
#include "pixels.hpp"

#include <string>
#include <vector>

namespace daifilm {

class Titles {
public:
    Titles(const std::vector<Title> &titles, const std::string &project) : titles_(titles), fonts_(project) {}

    // Loads every title's font once, so a missing file shows before the first picture.
    bool open_all(std::string *error);
    // Every title standing at film time `time`, onto an RGB picture.
    bool draw(double time, int width, int height, Picture *picture, std::string *error);
    // One title at `local` seconds of its own.
    bool draw_one(const Title &title, double local, int width, int height, Picture *picture, std::string *error);

private:
    const std::vector<Title> &titles_;
    FontCache fonts_;
};

}  // namespace daifilm

#endif
