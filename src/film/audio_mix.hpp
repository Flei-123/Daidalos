// The film's sound, mixed offline by the engine's audio: music files and events
// of a sound bank, as long as the pictures.
#ifndef DAI_FILM_AUDIO_MIX_HPP
#define DAI_FILM_AUDIO_MIX_HPP

#include "film.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daifilm {

const uint32_t MIX_RATE = 48000;

struct Mix {
    std::vector<float> stereo;      // interleaved, the whole film
    double music_end = -1;          // second the last music ran out, -1 = it was still playing
    std::vector<double> over_rest;  // dB of each of the film's speeches, see voice_level.hpp
    float lufs = 0;
    bool silent() const { return stereo.empty(); }
};

// `bank` is a path on disk, "" when the film plays no events. An empty mix
// without an error: the film names no sound.
bool mix_film(const Film &film, const std::string &project, const std::string &bank, Mix *out, std::string *error);

}  // namespace daifilm

#endif
