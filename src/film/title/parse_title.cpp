// The statements `say` (a title) and `style` (options several titles share).
#include "parse_state.hpp"

#include <algorithm>
#include <cctype>

namespace daifilm {
namespace {

const char *const DEFAULT_STYLE = "default";

struct Reading {
    Parsing &p;
    const Clock &clock;     // the title's: "end" and "%" are its own
    TitleStyle &style;
    Speech &speech;
};

typedef std::map<std::string, std::string> Options;

bool number(Reading &r, const std::string &text, float low, float high, float *out) {
    return (parse_float(text, out) && *out >= low && *out <= high) ||
           r.p.fail("'" + text + "' is not a number from " + std::to_string(low) + " to " + std::to_string(high));
}

bool seconds(Reading &r, const std::string &text, double *out) {
    return r.p.time(text, r.clock, out) && (*out >= 0 || r.p.fail("a time of a title cannot be negative"));
}

// "0.1", "0.1;0.14" or "0:0.1;1.5:0.14": one value or keys spread like a track's.
bool keys(Reading &r, const std::string &text, size_t numbers, Track *track) {
    std::vector<std::string> parts;
    for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
        end = text.find(';', at);
        parts.push_back(text.substr(at, end == std::string::npos ? end : end - at));
    }
    track->keys.clear();
    if (!r.p.keys(parts, r.clock, &track->keys)) return false;
    for (const Key &key : track->keys)
        if (key.value.follows_node || key.value.numbers.size() != numbers)
            return r.p.fail("'" + text + "' takes " + std::to_string(numbers) + " number(s) per key");
    return true;
}

bool motion(Reading &r, const std::string &text, Motion *out) {
    *out = Motion{};
    for (size_t at = 0, end = 0; end != std::string::npos; at = end + 1) {
        end = text.find(',', at);
        const std::string word = text.substr(at, end == std::string::npos ? end : end - at);
        if (word == "cut") out->cut = true;
        else if (word == "rise") out->rise = true;
        else if (word == "blur") out->blur = true;
        else if (word != "fade") return r.p.fail("enter=/exit= take cut, fade, rise, blur");
    }
    return true;
}

bool align(Reading &r, const std::string &text, Align *out) {
    if (text == "left") *out = Align::LEFT;
    else if (text == "center") *out = Align::CENTER;
    else if (text == "right") *out = Align::RIGHT;
    else return r.p.fail("align= is left, center or right");
    return true;
}

bool language(Reading &r, const std::string &text) {
    r.speech.lang = text;
    return text == "de" || text == "en" || r.p.fail("lang= is de or en");
}

bool caption(Reading &r, const std::string &text) {
    r.speech.captioned = text != "off";
    return text == "off" || text == "on" || r.p.fail("caption= is on or off");
}

typedef bool (*Option)(Reading &, const std::string &);

const struct { const char *name; Option read; } OPTIONS[] = {
    { "font", [](Reading &r, const std::string &v) { r.style.font = v; return true; } },
    { "align", [](Reading &r, const std::string &v) { return align(r, v, &r.style.align); } },
    { "size", [](Reading &r, const std::string &v) { return keys(r, v, 1, &r.style.size); } },
    { "x", [](Reading &r, const std::string &v) { return keys(r, v, 1, &r.style.x); } },
    { "y", [](Reading &r, const std::string &v) { return keys(r, v, 1, &r.style.y); } },
    { "tracking", [](Reading &r, const std::string &v) { return keys(r, v, 1, &r.style.tracking); } },
    { "opacity", [](Reading &r, const std::string &v) { return keys(r, v, 1, &r.style.opacity); } },
    { "color", [](Reading &r, const std::string &v) { return keys(r, v, 3, &r.style.color); } },
    { "leading", [](Reading &r, const std::string &v) { return number(r, v, 0.5f, 4, &r.style.leading); } },
    { "shadow", [](Reading &r, const std::string &v) { return number(r, v, 0, 1, &r.style.shadow); } },
    { "soft", [](Reading &r, const std::string &v) { return number(r, v, 0, 1, &r.style.soft); } },
    { "ground", [](Reading &r, const std::string &v) { return number(r, v, 0, 1, &r.style.ground); } },
    { "enter", [](Reading &r, const std::string &v) { return motion(r, v, &r.style.enter); } },
    { "exit", [](Reading &r, const std::string &v) { return motion(r, v, &r.style.exit); } },
    { "enter_time", [](Reading &r, const std::string &v) { return seconds(r, v, &r.style.enter_time); } },
    { "exit_time", [](Reading &r, const std::string &v) { return seconds(r, v, &r.style.exit_time); } },
    { "pace", [](Reading &r, const std::string &v) { return seconds(r, v, &r.style.pace); } },
    { "by", [](Reading &r, const std::string &v) { r.speech.speaker = v; return true; } },
    { "voice", [](Reading &r, const std::string &v) { r.speech.voice = v; return true; } },
    { "volume", [](Reading &r, const std::string &v) { return number(r, v, 0, 4, &r.speech.volume); } },
    { "lang", language },
    { "caption", caption },
};

bool read_options(Reading &r, const Options &options) {
    for (const auto &option : options) {
        Option read = nullptr;
        for (const auto &entry : OPTIONS)
            if (option.first == entry.name) read = entry.read;
        if (!read) return r.p.fail("unknown title option '" + option.first + "=' (docs/FILM.md)");
        if (!read(r, option.second)) return false;
    }
    return true;
}

// Cuts the next word off `text`.
std::string take_word(std::string *text) {
    const size_t end = text->find_first_of(" \t");
    const std::string word = text->substr(0, end);
    const size_t from = end == std::string::npos ? end : text->find_first_not_of(" \t", end);
    *text = from == std::string::npos ? "" : text->substr(from);
    return word;
}

// "size=0.1" is an option; "=" or "x<=1" are words of the text.
bool looks_like_option(const std::string &word) {
    const size_t eq = word.find('=');
    return eq != std::string::npos && eq > 0 &&
           std::all_of(word.begin(), word.begin() + eq, [](unsigned char c) { return std::islower(c) || c == '_'; });
}

// Options in front of the text, taken out of it.
Options leading_options(std::string *text) {
    Options out;
    while (!text->empty()) {
        std::string rest = *text;
        const std::string word = take_word(&rest);
        if (!looks_like_option(word)) break;
        const size_t eq = word.find('=');
        out[word.substr(0, eq)] = word.substr(eq + 1);
        *text = rest;
    }
    return out;
}

// The default style, then the named one, then the line's own options.
bool merged_options(Parsing &p, Options own, Options *out) {
    *out = p.styles[DEFAULT_STYLE];
    const auto named = own.find("style");
    if (named != own.end()) {
        const auto found = p.styles.find(named->second);
        if (found == p.styles.end()) return p.fail("no style '" + named->second + "' (a 'style' line comes first)");
        for (const auto &option : found->second) (*out)[option.first] = option.second;
        own.erase(named);
    }
    for (const auto &option : own) (*out)[option.first] = option.second;
    return true;
}

std::vector<std::string> rows_of(const std::string &text) {
    std::vector<std::string> rows;
    size_t at = 0;
    for (size_t end; (end = text.find("\\n", at)) != std::string::npos; at = end + 2)
        rows.push_back(text.substr(at, end - at));
    rows.push_back(text.substr(at));
    return rows;
}

}  // namespace

bool statement_say(Parsing &p, const Line &line) {
    const char *const usage = "say <start> <end> [by= voice= style= size= x= y= align= ...] <text> (docs/FILM.md)";
    std::string text = line.rest;
    Title title;
    Speech speech;
    title.line = speech.line = line.number;
    const Clock block = p.block_clock();
    if (!p.time(take_word(&text), block, &title.start) || !p.time(take_word(&text), block, &title.end)) return false;
    Options options;
    if (!merged_options(p, leading_options(&text), &options)) return false;
    Clock own = block;
    own.length = title.end - title.start;
    Reading reading{ p, own, title.style, speech };
    if (own.length <= 0) return p.fail(usage);
    if (!read_options(reading, options)) return false;
    if (text.empty() && speech.voice.empty()) return p.fail(usage);
    title.start = speech.start = title.start + p.block_start();
    title.end = speech.end = title.end + p.block_start();
    title.rows = rows_of(text);
    speech.text = text;
    speech.captioned = speech.captioned && !text.empty();
    if (speech.captioned) p.film->titles.push_back(std::move(title));
    if (!speech.speaker.empty() || !speech.voice.empty()) p.film->speeches.push_back(std::move(speech));
    return true;
}

bool statement_style(Parsing &p, const Line &line) {
    if (line.words.size() != 1) return p.fail("style <name> option=value ...");
    TitleStyle scratch;
    Speech unspoken;
    Clock own = p.block_clock();
    own.length = 1;     // only to find mistakes here; "end" means each title's own later
    Reading reading{ p, own, scratch, unspoken };
    if (!read_options(reading, line.options)) return false;
    Options &style = p.styles[line.words[0]];
    for (const auto &option : line.options) style[option.first] = option.second;
    return true;
}

}  // namespace daifilm
