// The recordings of a film on the materials of the running game.
#ifndef DAI_FILM_SCREENS_HPP
#define DAI_FILM_SCREENS_HPP

#include "film.hpp"
#include "video_source.hpp"
#include "dai_render.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace daifilm {

class Screens {
public:
    Screens(const Film &film, const std::string &project) : film_(film), project_(project) {}

    // The recording of one statement, opened on first use; null with a reason.
    VideoSource *source(const Video &video, std::string *error);
    // Every recording of the film, so that a missing file shows at once.
    bool open_all(std::string *error);

    // Puts the pictures of film time `time` on the materials of `shot`, whose
    // scene has to be loaded.
    bool show(dai_renderer *renderer, const Shot &shot, double time, std::string *error);
    // Statements whose material none of the shown pictures had.
    std::vector<const Video *> unseen() const;
    // Before the renderer goes away.
    void release();

private:
    struct Screen {
        std::unique_ptr<VideoSource> source;
        dai_texture display = 0;
        uint32_t width = 0, height = 0;     // of the display, black borders included
        long picture = -1;                  // the one it shows
        bool found = false;                 // a shown scene had the material
    };
    bool update(const Video &video, double time, Screen &screen, std::string *error);
    bool size_display(const Video &video, float surface, Screen &screen, std::string *error);

    const Film &film_;
    const std::string project_;
    dai_renderer *renderer_ = nullptr;
    std::map<const Video *, Screen> screens_;
    std::vector<uint8_t> canvas_;
};

// The size of a display that holds a whole `width` x `height` picture and has
// the shape `aspect` (width / height, 0 = the picture's own).
void display_size(uint32_t width, uint32_t height, double aspect, uint32_t *out_width, uint32_t *out_height);

}  // namespace daifilm

#endif
