// How sound gets from a source to the ear when something stands between them: around it.
#ifndef DAI_GAME_SOUND_PATH_HPP
#define DAI_GAME_SOUND_PATH_HPP

#include "daidalos.h"

#include <functional>

namespace daigame {

// Metres from the first point towards the second until something solid, negative when nothing is.
using FirstHit = std::function<float(dai_vec3 from, dai_vec3 to)>;

// A search that may be spread over many ticks; ear and source are those it began with.
struct SoundPath {
    float muffled = 0;          // 0 open .. 1 no way around, of the last finished search
    int next = 0;               // way around to try next, 0 = begin anew
    dai_vec3 ear{}, source{}, corner{}, side{};
};

// Casts about `rays` rays at most and returns how many it did. The search is over when `next` is 0 again.
int search_sound_path(SoundPath *path, dai_vec3 ear, dai_vec3 source, const FirstHit &first_hit, int rays);

// How dull `detour` metres more than the straight line make a sound.
float muffled_by_detour(float detour);

}  // namespace daigame

#endif
