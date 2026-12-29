// How each kind of film is cut: the data film.plan works from.
#ifndef DAI_FILM_DIRECTION_PLAN_RULES_HPP
#define DAI_FILM_DIRECTION_PLAN_RULES_HPP

#include <string>
#include <vector>

namespace daifilm {
namespace direction {

// What follows the subject on a frame line.
struct Recipe {
    const char *words;
};

struct Genre {
    const char *name;
    float bpm;
    float longest;                  // seconds of one shot; a longer step is cut into several
    const char *light;              // of steps without a mood, "" = the scene's own light
    const char *effects;            // for the whole film, "" = the default look
    Recipe opening;
    std::vector<Recipe> middle;     // used in turn
    Recipe important;
    Recipe ending;
};

const Genre *genre_named(const std::string &name);
std::string genre_words();
// The light line's options for a mood, null for an unknown one.
const char *mood_light(const std::string &mood);
std::string mood_words();

}  // namespace direction
}  // namespace daifilm

#endif
