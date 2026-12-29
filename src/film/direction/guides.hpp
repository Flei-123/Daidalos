// Composition guides painted over a picture of film.sheet: thirds, and the box
// of the shot's subject.
#ifndef DAI_FILM_DIRECTION_GUIDES_HPP
#define DAI_FILM_DIRECTION_GUIDES_HPP

#include "../film.hpp"
#include "../pixels.hpp"
#include "../stage.hpp"

namespace daifilm {
namespace direction {

// The stage must stand at the moment the picture was taken.
void draw_guides(Picture &picture, int width, int height, const Shot &shot, const Moment &moment);

}  // namespace direction
}  // namespace daifilm

#endif
