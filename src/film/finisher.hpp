// From what the renderer delivers to a picture of the film: dissolves, titles, fades.
#ifndef DAI_FILM_FINISHER_HPP
#define DAI_FILM_FINISHER_HPP

#include "film.hpp"
#include "pixels.hpp"
#include "title/paint.hpp"

#include <map>
#include <string>

namespace daifilm {

struct Plate {
    int index = 0;              // of the film's picture
    bool beneath = false;       // the shot that dissolves away; the one that covers it comes later
    std::vector<uint8_t> rgba;
};

class Finisher {
public:
    Finisher(const Film &film, Titles &titles) : film_(film), titles_(titles) {}

    // For a plate that is beneath another there is no picture yet: `out` is empty.
    bool finish(const Plate &plate, Picture *out, std::string *error);

private:
    const Film &film_;
    Titles &titles_;
    std::map<int, Picture> beneath_;
};

}  // namespace daifilm

#endif
