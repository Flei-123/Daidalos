// Music and sound events.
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

}  // namespace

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
    if (line.words.size() != 1) return p.fail("music <file> [at= offset= volume= fade_in= fade_out= duck=]");
    Music music;
    music.file = line.words[0];
    if (!number_option(p, line, "volume", &music.volume) || !number_option(p, line, "duck", &music.duck) ||
        !time_option(p, line, "at", &music.at) ||
        !time_option(p, line, "offset", &music.offset) || !time_option(p, line, "fade_in", &music.fade_in) ||
        !time_option(p, line, "fade_out", &music.fade_out))
        return false;
    music.at += p.block_start();
    p.film->music.push_back(std::move(music));
    return true;
}

}  // namespace daifilm
