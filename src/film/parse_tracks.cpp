// Tracks and pulses: values that change over a block.
#include "parse_state.hpp"

#include <algorithm>

namespace daifilm {
namespace {

const char *const EASES[] = { "smooth", "linear", "in", "out", "hold" };

bool parse_value(const std::string &text, Value *value) {
    if (text.size() > 1 && text[0] == '@') {
        value->follows_node = true;
        const size_t sign = text.find('+', 1);
        value->word = text.substr(1, sign == std::string::npos ? std::string::npos : sign - 1);
        return sign == std::string::npos || parse_numbers(text.substr(sign + 1), &value->numbers);
    }
    if (!parse_numbers(text, &value->numbers)) {
        value->numbers.clear();
        value->word = text;
    }
    return true;
}

// "1.5:0,1,0" is a timed key, "0,1,0" one that is spread over the block.
bool parse_key(Parsing &p, const Clock &clock, const std::string &text, double spread, Key *key) {
    const size_t colon = text.find(':');
    key->time = spread;
    if (colon != std::string::npos && !p.time(text.substr(0, colon), clock, &key->time)) return false;
    if (!parse_value(text.substr(colon == std::string::npos ? 0 : colon + 1), &key->value))
        return p.fail("'" + text + "' is not a value");
    return true;
}

bool parse_ease(Parsing &p, const Line &line, Ease *ease) {
    const auto it = line.options.find("ease");
    if (it == line.options.end()) return true;
    for (size_t i = 0; i < sizeof(EASES) / sizeof(EASES[0]); ++i)
        if (it->second == EASES[i]) { *ease = (Ease)i; return true; }
    return p.fail("ease is smooth, linear, in, out or hold");
}

}  // namespace

bool statement_track(Parsing &p, const Line &line) {
    if (line.words.empty()) return p.fail("'" + line.keyword + "' needs at least one value");
    Track track;
    track.target = line.keyword;
    track.line = line.number;
    if (!parse_ease(p, line, &track.ease)) return false;
    if (!p.keys(line.words, p.block_clock(), &track.keys)) return false;
    for (const Track &other : p.lane().tracks)
        if (other.target == track.target) return p.fail("'" + track.target + "' already has a track in this block");
    p.lane().tracks.push_back(std::move(track));
    return true;
}

bool Parsing::keys(const std::vector<std::string> &texts, const Clock &c, std::vector<Key> *out) {
    for (size_t i = 0; i < texts.size(); ++i) {
        const double spread = texts.size() > 1 ? c.length * (double)i / (double)(texts.size() - 1) : 0;
        Key key;
        if (!parse_key(*this, c, texts[i], spread, &key)) return false;
        if (!out->empty() && key.time <= out->back().time) return fail("key times must go up");
        out->push_back(std::move(key));
    }
    return true;
}

bool Parsing::moments(const Line &line, size_t first_word, std::vector<double> *out) {
    const Clock clock = block_clock();
    const auto every = line.options.find("every");
    if (every != line.options.end()) {
        double step = 0, from = 0, to = clock.length;
        if (!time(every->second, clock, &step)) return false;
        const auto option = [&](const char *name, double *value) {
            const auto it = line.options.find(name);
            return it == line.options.end() || time(it->second, clock, value);
        };
        if (!option("from", &from) || !option("to", &to)) return false;
        if (step < 0.01) return fail("every= must be at least 0.01 s");
        for (int i = 0; from + i * step < to - 1e-6; ++i) out->push_back(from + i * step);
        return true;
    }
    for (size_t i = first_word; i < line.words.size(); ++i) {
        if (line.words[i] != "on") {
            double t = 0;
            if (!time(line.words[i], clock, &t)) return false;
            out->push_back(t);
            continue;
        }
        if (++i >= line.words.size() || !marks.count(line.words[i])) return fail("'on' needs the name of a mark");
        for (double t : marks[line.words[i]]) {
            const double local = t - block_start();
            if (local > -1e-6 && local < clock.length - 1e-6) out->push_back(local);
        }
    }
    return true;
}

bool statement_pulse(Parsing &p, const Line &line) {
    if (line.words.size() < 2) return p.fail("pulse <target> <amount> <times | on mark | every=...>");
    Pulse pulse;
    pulse.target = line.words[0];
    pulse.line = line.number;
    if (!parse_numbers(line.words[1], &pulse.amount)) return p.fail("the amount of a pulse is a number or r,g,b");
    const Clock clock = p.block_clock();
    for (const auto &option : { std::make_pair("decay", &pulse.decay), std::make_pair("attack", &pulse.attack) }) {
        const auto it = line.options.find(option.first);
        if (it != line.options.end() && !p.time(it->second, clock, option.second)) return false;
    }
    if (pulse.decay <= 0) return p.fail("decay must be above zero");
    if (!p.moments(line, 2, &pulse.times)) return false;
    std::sort(pulse.times.begin(), pulse.times.end());
    p.lane().pulses.push_back(std::move(pulse));
    return true;
}

}  // namespace daifilm
