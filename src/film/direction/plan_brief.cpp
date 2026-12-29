#include "plan_brief.hpp"

#include "../words.hpp"

namespace daifilm {
namespace direction {
namespace {

// Film statements a brief may carry along unchanged.
const char *const PASSED[] = { "size", "fps", "scene", "music", "bank", "effects", "blur", "style", "sound", "mark" };

bool passes(const std::string &keyword) {
    for (const char *k : PASSED)
        if (keyword == k) return true;
    return false;
}

bool step_option(Step &s, const std::string &name, const std::string &value, std::string *why) {
    if (name == "seconds") {
        if (parse_float(value, &s.seconds) && s.seconds >= 0.5f && s.seconds <= 120) return true;
        *why = "seconds= takes 0.5 to 120";
    } else if (name == "mood") {
        s.mood = value;
        if (mood_light(value)) return true;
        *why = "mood= is one of " + mood_words();
    } else if (name == "partner") { s.partner = value; return true; }
    else if (name == "scene") { s.scene = value; return true; }
    else if (name == "important") { s.important = value != "0"; return true; }
    else if (name == "moving") { s.moving = value != "0"; return true; }
    else *why = "step options: seconds= mood= partner= scene= important=1 moving=1";
    return false;
}

bool read_line(const Line &line, const std::string &raw, Brief *out, std::string *why) {
    if (line.keyword == "genre") {
        out->genre = line.words.size() == 1 ? genre_named(line.words[0]) : nullptr;
        if (out->genre) return true;
        *why = "genre is one of " + genre_words();
        return false;
    }
    if (line.keyword == "tempo") {
        float beats = 4;
        if (!line.words.empty() && parse_float(line.words[0], &out->bpm) && out->bpm >= 20 && out->bpm <= 400) {
            if (line.words.size() > 1 && parse_float(line.words[1], &beats) && beats >= 1)
                out->beats_per_bar = (int)beats;
            return true;
        }
        *why = "tempo <beats per minute> [beats per bar]";
        return false;
    }
    if (line.keyword == "step") {
        Step s;
        s.line = line.number;
        if (line.words.size() == 1) s.subjects = comma_names(line.words[0]);
        if (s.subjects.empty() || s.subjects.size() > 2) {
            *why = "step <node[,second]> [options]";
            return false;
        }
        for (const auto &option : line.options)
            if (!step_option(s, option.first, option.second, why)) return false;
        out->steps.push_back(s);
        return true;
    }
    if (line.keyword == "say" && !out->steps.empty()) {
        out->steps.back().says.push_back(line.rest);
        return true;
    }
    if (passes(line.keyword)) {
        out->head.push_back(raw);
        return true;
    }
    *why = "a brief takes genre, tempo, step, say (after its step) and the film's own head lines";
    return false;
}

}  // namespace

bool read_brief(const std::string &text, Brief *out, std::string *error) {
    *out = Brief{};
    int number = 0;
    for (size_t at = 0; at <= text.size(); ++number) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string raw = text.substr(at, end - at);
        at = end + 1;
        Line line;
        std::string why;
        if (!split_line(raw, number + 1, &line) || read_line(line, raw, out, &why)) continue;
        *error = "line " + std::to_string(number + 1) + ": " + why;
        return false;
    }
    if (!out->genre) *error = "a brief needs a 'genre' line: " + genre_words();
    else if (out->steps.empty()) *error = "a brief needs at least one 'step'";
    else return true;
    return false;
}

}  // namespace direction
}  // namespace daifilm
