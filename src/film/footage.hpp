// The full screen picture of a `footage` shot, drawn by the renderer so that
// grade, vignette and grain reach it like a rendered scene.
#ifndef DAI_FILM_FOOTAGE_HPP
#define DAI_FILM_FOOTAGE_HPP

#include "screens.hpp"

#include <string>
#include <vector>

namespace daifilm {

class Footage {
public:
    // Lays the recording's picture of film time `time` over the next frames,
    // black around it where the shapes differ.
    bool show(dai_renderer *renderer, Screens &screens, const Video &video, double time, std::string *error);
    // The next frames show the scene again.
    void hide();
    // Before the renderer goes away.
    void release();

private:
    bool upload(const Frame &frame, std::string *error);

    dai_renderer *renderer_ = nullptr;
    dai_texture texture_ = 0;
    const Video *video_ = nullptr;
    long picture_ = -1;
    std::vector<uint8_t> rgba_;
};

}  // namespace daifilm

#endif
