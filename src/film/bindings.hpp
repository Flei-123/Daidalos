// What the targets of a shot's tracks and pulses mean in its loaded scene.
#ifndef DAI_FILM_BINDINGS_HPP
#define DAI_FILM_BINDINGS_HPP

#include "curve.hpp"
#include "film.hpp"
#include "daidalos.h"
#include "dai_doc.h"

#include <string>
#include <vector>

namespace daifilm {

enum class TargetKind { CAMERA, EFFECT, ENVIRONMENT, CLIP, CLIP_SPEED, CLIP_TIME, AIM, PROPERTY };

struct Binding {
    TargetKind kind = TargetKind::PROPERTY;
    std::string name;               // "eye", "exposure", "bloom_strength", a property path
    dai_node node = DAI_INVALID_NODE;
    const Track *track = nullptr;
    double track_shift = 0;         // added to shot time for the track's own clock
    std::vector<std::pair<const Pulse *, double>> pulses;   // with that shift
    std::vector<float> base;        // what the scene says, before any track
    std::string base_word;
    bool word_valued = false;       // said by the scene's kind, a word may be empty
    // The numbers at `time` (shot seconds): track or base, plus the pulses.
    std::vector<float> numbers(double time, const NodePlace &place) const;
    // The word at `time`; the scene's own without a track.
    std::string word(double time) const;
};

// Resolves every target of the film block and of `shot` against the loaded
// scene. The shot's track wins over the film's. false with "line N: reason".
bool bind_shot(const Film &film, const Shot &shot, std::vector<Binding> *out, std::string *error);

}  // namespace daifilm

#endif
