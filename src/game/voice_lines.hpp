// The lines the running game has synthesised, see game_voice.cpp.
#ifndef DAI_GAME_VOICE_LINES_HPP
#define DAI_GAME_VOICE_LINES_HPP

#include "dai_audio_voice.h"

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace daigame {

struct SpeechFree {
    void operator()(dai_speech *speech) const { dai_speech_free(speech); }
};

struct VoiceLine {
    std::string event;                             // its name in the mixer
    std::unique_ptr<dai_speech, SpeechFree> speech;
    std::vector<dai_speech_word> words;            // texts point into `speech`
};

struct VoiceLines {
    std::map<std::string, VoiceLine> by_request;   // the same words are rendered once
    std::vector<std::pair<double, const VoiceLine *>> started;   // handle -> line, newest last
};

}  // namespace daigame

#endif
