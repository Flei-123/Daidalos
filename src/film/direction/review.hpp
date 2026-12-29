// What film.check says about pictures that look amateurish: composition per
// shot (review.cpp) and what goes wrong between shots (review_cuts.cpp).
#ifndef DAI_FILM_DIRECTION_REVIEW_HPP
#define DAI_FILM_DIRECTION_REVIEW_HPP

#include "../check_report.hpp"
#include "../film.hpp"
#include "../pixels.hpp"
#include "../stage.hpp"
#include "../title/layout.hpp"
#include "shot_record.hpp"

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

class Review {
public:
    Review(const Film &film, const std::string &project, Report &report)
        : film_(film), fonts_(project), report_(report), records_(film.shots.size()) {}

    // Every picture film.check looks at, in order, with the stage standing at it.
    void look(size_t shot, double time, const Picture &picture, int width, int height, const Moment &moment,
              const Director &director);
    // What only all shots together show.
    void finish();

private:
    void compose(const Shot &shot, double time, const Picture &picture, int width, int height, const Moment &moment,
                 const Director &director, ShotRecord *record);
    void titles(const Shot &shot, double time, const Picture &picture, int width, int height);
    void speed(const Shot &shot, double time, const daigame::Camera &camera, ShotRecord *record);

    const Film &film_;
    FontCache fonts_;
    Report &report_;
    std::vector<ShotRecord> records_;
};

// Repeated set ups, crossed lines and jumps of exposure.
void judge_sequence(const Film &film, const std::vector<ShotRecord> &records, Report &report);

}  // namespace direction
}  // namespace daifilm

#endif
