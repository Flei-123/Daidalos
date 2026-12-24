// The film file (docs/FILM.md): one statement per line, "#" starts a comment,
// lines after "shot" belong to that shot.
#ifndef DAI_FILM_PARSE_HPP
#define DAI_FILM_PARSE_HPP

#include "film.hpp"

#include <string>

namespace daifilm {

// false with "line N: reason" in *error.
bool parse_film(const std::string &text, Film *film, std::string *error);

}  // namespace daifilm

#endif
