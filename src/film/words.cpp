#include "words.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace daifilm {

bool split_line(const std::string &text, int number, Line *line) {
    const char *const blanks = " \t\r";
    *line = Line{};
    line->number = number;
    size_t at = text.find_first_not_of(blanks);
    if (at == std::string::npos || text[at] == '#') return false;
    while (at != std::string::npos && text[at] != '#') {
        const size_t end = text.find_first_of(blanks, at);
        const std::string word = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
        const size_t eq = word.find('=');
        if (line->keyword.empty()) {
            line->keyword = word;
            const size_t from = end == std::string::npos ? std::string::npos : text.find_first_not_of(blanks, end);
            if (from != std::string::npos) line->rest = text.substr(from, text.find_last_not_of(blanks) - from + 1);
        } else if (eq != std::string::npos && eq > 0) {
            line->options[word.substr(0, eq)] = word.substr(eq + 1);
        } else {
            line->words.push_back(word);
        }
        at = end == std::string::npos ? end : text.find_first_not_of(blanks, end);
    }
    return true;
}

bool parse_float(const std::string &text, float *out) {
    char *end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    if (end == text.c_str() || *end || !std::isfinite(v)) return false;
    *out = v;
    return true;
}

bool parse_numbers(const std::string &text, std::vector<float> *out) {
    out->clear();
    size_t at = 0;
    while (true) {
        const size_t comma = text.find(',', at);
        float v = 0;
        if (!parse_float(text.substr(at, comma == std::string::npos ? std::string::npos : comma - at), &v))
            return false;
        out->push_back(v);
        if (comma == std::string::npos) return true;
        at = comma + 1;
    }
}

std::vector<std::string> comma_names(const std::string &list) {
    std::vector<std::string> out;
    for (size_t at = 0; at < list.size();) {
        const size_t comma = std::min(list.find(',', at), list.size());
        if (comma > at) out.push_back(list.substr(at, comma - at));
        at = comma + 1;
    }
    return out;
}

}  // namespace daifilm
