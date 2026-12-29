// Words somebody says: the speaker's mouth, as tracks of the shots he is in. The recording
// itself is mixed in audio_mix.cpp.
#ifndef DAI_FILM_SPEECH_HPP
#define DAI_FILM_SPEECH_HPP

#include "film.hpp"

#include <set>
#include <string>

namespace daifilm {

// The mouth follows the recording. Where it is not there yet, or the line has none, the words
// alone move it, faster than natural if they would not fit their time.
bool let_speak(Film *film, const std::string &project, std::string *error);

// Finds a by= that names nobody: a line may be spoken over a shot without its speaker, but not
// over shots that all lack him.
class SpeakerSearch {
public:
    explicit SpeakerSearch(const Film &film) : film_(film) {}
    // With the shot's scene on stage. false: the speaker stands there without a face.
    bool look_in(const Shot &shot, std::string *error);
    bool found_all(std::string *error) const;

private:
    const Film &film_;
    std::set<const Shot *> searched_;
    std::set<const Speech *> found_;
};

}  // namespace daifilm

#endif
