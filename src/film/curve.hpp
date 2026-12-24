// The value of a track or a pulse at a moment.
#ifndef DAI_FILM_CURVE_HPP
#define DAI_FILM_CURVE_HPP

#include "film.hpp"

#include <functional>
#include <string>
#include <vector>

namespace daifilm {

// Where the node an "@Node" key names stands right now.
typedef std::function<bool(const std::string &node, float out[3])> NodePlace;

// The numbers of one key, "@Node+offset" resolved. false for a word key or a
// node that does not exist.
bool key_numbers(const Key &key, const NodePlace &place, std::vector<float> *out);

// Before the first key its value, after the last one that one. Numbers come in
// the size of the first key. SMOOTH passes through every key without
// overshooting and starts and stops gently.
bool sample_track(const Track &track, double time, const NodePlace &place, std::vector<float> *out);

// The word that holds at `time` (clip, material, asset).
const std::string &sample_word(const Track &track, double time);

// 0 before every moment, up to 1 per moment just after it, fading out again.
float pulse_level(const Pulse &pulse, double time);

}  // namespace daifilm

#endif
