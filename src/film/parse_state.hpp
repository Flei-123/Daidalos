// What the statement handlers share while a film file is read.
#ifndef DAI_FILM_PARSE_STATE_HPP
#define DAI_FILM_PARSE_STATE_HPP

#include "film.hpp"
#include "time_value.hpp"
#include "words.hpp"

#include <map>
#include <string>
#include <vector>

namespace daifilm {

struct Parsing {
    Film *film = nullptr;
    Clock clock;                                        // of the whole film
    std::map<std::string, std::vector<double>> marks;   // film seconds
    std::map<std::string, std::map<std::string, std::string>> styles;    // of titles: option = value
    Shot *shot = nullptr;                               // null: the film block
    std::string why;                                    // of the last failure

    Lane &lane() { return shot ? static_cast<Lane &>(*shot) : static_cast<Lane &>(*film); }
    double block_start() const { return shot ? shot->start : 0.0; }
    Clock block_clock() const;                          // "%" and "end" refer to this block
    bool fail(const std::string &text) { why = text; return false; }
    bool time(const std::string &text, const Clock &c, double *out) { return parse_time(text, c, out, &why); }
    // "value" or "time:value" texts into keys, spread over the clock's length.
    bool keys(const std::vector<std::string> &texts, const Clock &c, std::vector<Key> *out);
    // Times of a list of words, "on <mark>" or the every= option; block relative.
    bool moments(const Line &line, size_t first_word, std::vector<double> *out);
};

bool statement_track(Parsing &p, const Line &line);     // "<target> <key> <key> ..."
bool statement_pulse(Parsing &p, const Line &line);
bool statement_say(Parsing &p, const Line &line);
bool statement_style(Parsing &p, const Line &line);
bool statement_sound(Parsing &p, const Line &line);
bool statement_music(Parsing &p, const Line &line);
bool statement_video(Parsing &p, const Line &line);
bool statement_footage(Parsing &p, const Line &line);
bool statement_frame(Parsing &p, const Line &line);
bool statement_light(Parsing &p, const Line &line);
bool statement_allow(Parsing &p, const Line &line);

}  // namespace daifilm

#endif
