// Subtitles, music and sound events.
#include "parse_state.hpp"

#include <algorithm>

namespace daifilm {
namespace {

bool number_option(Parsing &p, const Line &line, const char *name, float *value) {
    const auto it = line.options.find(name);
    if (it == line.options.end()) return true;
    return parse_float(it->second, value) ? true : p.fail(std::string(name) + "= takes a number");
}

bool time_option(Parsing &p, const Line &line, const char *name, double *value) {
    const auto it = line.options.find(name);
    return it == line.options.end() || p.time(it->second, p.block_clock(), value);
}

// Cuts the next word off `text`.
std::string take_word(std::string *text) {
    const size_t end = text->find_first_of(" \t");
    const std::string word = text->substr(0, end);
    const size_t from = end == std::string::npos ? end : text->find_first_not_of(" \t", end);
    *text = from == std::string::npos ? "" : text->substr(from);
    return word;
}

bool caption_option(const std::string &word, Caption *caption) {
    const size_t eq = word.find('=');
    if (eq == std::string::npos) return false;
    const std::string name = word.substr(0, eq), value = word.substr(eq + 1);
    std::vector<float> colour;
    if (name == "size") return parse_float(value, &caption->size);
    if (name == "y") return parse_float(value, &caption->height);
    if (name != "color" || !parse_numbers(value, &colour) || colour.size() != 3) return false;
    std::copy(colour.begin(), colour.end(), caption->color);
    return true;
}

}  // namespace

// The text is taken as typed: it may contain '=' and '#'.
bool statement_say(Parsing &p, const Line &line) {
    std::string text = line.rest;
    Caption caption;
    const Clock clock = p.block_clock();
    if (!p.time(take_word(&text), clock, &caption.start) || !p.time(take_word(&text), clock, &caption.end))
        return false;
    for (std::string rest = text; !rest.empty(); text = rest)
        if (!caption_option(take_word(&rest), &caption)) break;
    if (text.empty() || caption.end <= caption.start) return p.fail("say <start> <end> [size= y= color=] <text>");
    caption.start += p.block_start();
    caption.end += p.block_start();
    caption.text = text;
    p.film->captions.push_back(std::move(caption));
    return true;
}

bool statement_sound(Parsing &p, const Line &line) {
    if (line.words.empty()) return p.fail("sound <event> <times | on mark | every=...>");
    Sound sound;
    sound.event = line.words[0];
    sound.line = line.number;
    std::vector<double> times;
    if (!number_option(p, line, "volume", &sound.volume) || !number_option(p, line, "pitch", &sound.pitch) ||
        !p.moments(line, 1, &times))
        return false;
    for (double t : times) {
        sound.time = p.block_start() + t;
        p.film->sounds.push_back(sound);
    }
    return true;
}

bool statement_music(Parsing &p, const Line &line) {
    if (line.words.size() != 1) return p.fail("music <file> [at= offset= volume= fade_in= fade_out=]");
    Music music;
    music.file = line.words[0];
    if (!number_option(p, line, "volume", &music.volume) || !time_option(p, line, "at", &music.at) ||
        !time_option(p, line, "offset", &music.offset) || !time_option(p, line, "fade_in", &music.fade_in) ||
        !time_option(p, line, "fade_out", &music.fade_out))
        return false;
    music.at += p.block_start();
    p.film->music.push_back(std::move(music));
    return true;
}

}  // namespace daifilm
