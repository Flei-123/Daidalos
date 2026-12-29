// The pieces of one line: plain words and name=value options.
#ifndef DAI_FILM_WORDS_HPP
#define DAI_FILM_WORDS_HPP

#include <map>
#include <string>
#include <vector>

namespace daifilm {

struct Line {
    std::string keyword;                        // the first word
    std::vector<std::string> words;             // the others without '='
    std::map<std::string, std::string> options; // name=value
    std::string rest;                           // everything behind the keyword, as typed
    int number = 0;
};

// "a,b" into its names; empty ones are dropped.
std::vector<std::string> comma_names(const std::string &list);

// false for a blank or comment line.
bool split_line(const std::string &text, int number, Line *line);

bool parse_float(const std::string &text, float *out);
// "1,2,3" or a single number.
bool parse_numbers(const std::string &text, std::vector<float> *out);

}  // namespace daifilm

#endif
