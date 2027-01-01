#include "describe.hpp"

#include "catalogue.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>

namespace daihuman {
namespace {

enum class Means { FIELD, OLD_MAN, OLD_WOMAN, SIZE, COLOUR, HAIR_WORD, THING, WEAR, ROLE };

struct Word { const char *aliases; Means means; const char *key; const char *value; };

const Word WORDS[] = {
#include "describe_words.inc"
};

/* Carry no trait: not worth reporting as ignored. */
const char FILLERS[] = "a|an|the|and|with|in|of|who|is|has|wearing|wears|very|years|year|tall|ein|eine|einen|einem|einer|"
                       "der|die|das|und|mit|im|trägt|sehr|jahre|jahren|jährige|jähriger|person|er|sie|hat|m|cm|in|seinen|ihren|seinem|ihrem";

const double AVERAGE_MALE = 1.76, AVERAGE_FEMALE = 1.64;    /* metres, what "tall" and "short" scale */
const double CENTIMETRES = 100;
const uint32_t SEEDS = 1000000;
const int REACH = 2;        /* "short grey hair": a size this close before "hair" means its length */

bool listed(const char *aliases, const std::string &word) {
    for (const char *at = aliases; *at;) {
        const char *end = std::strchr(at, '|');
        const size_t length = end ? static_cast<size_t>(end - at) : std::strlen(at);
        if (word.size() == length && word.compare(0, length, at, length) == 0) return true;
        at += length + (end ? 1 : 0);
    }
    return false;
}

/* ASCII and the German capitals; UTF-8 bytes otherwise stay. */
std::string lower(std::string s) {
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 'a' - 'A';
        else if (static_cast<unsigned char>(s[i]) == 0xC3 && i + 1 < s.size()) {
            const unsigned char next = static_cast<unsigned char>(s[i + 1]);
            if (next == 0x84 || next == 0x96 || next == 0x9C) s[i + 1] = static_cast<char>(next + 0x20);
        }
    }
    return s;
}

std::vector<std::string> words_of(const std::string &sentence) {
    std::vector<std::string> out(1);
    for (size_t i = 0; i < sentence.size(); ++i) {
        const char c = sentence[i];
        const bool decimal = (c == '.' || c == ',') && i > 0 && i + 1 < sentence.size() &&
                             std::isdigit(static_cast<unsigned char>(sentence[i - 1])) &&
                             std::isdigit(static_cast<unsigned char>(sentence[i + 1]));
        if (decimal) out.back() += '.';
        else if (std::strchr(" \t\r\n.,;:!?()\"'", c)) { if (!out.back().empty()) out.emplace_back(); }
        else out.back() += c;
    }
    if (out.back().empty()) out.pop_back();
    return out;
}

struct Reading {
    std::map<std::string, std::string> fields;     /* key -> JSON */
    std::vector<std::pair<std::string, std::string>> wear;    /* item, colour */
    std::vector<std::string>           role;
    std::string                        colour, colour_word;
    double                             size = 0;
    int                                at = 0, size_at = -REACH - 1;
};

/* "70", "70-year-old", "70-jährige": an age; "1.85" or "185 cm": a height. */
bool read_number(const std::string &word, Reading &r) {
    if (!std::isdigit(static_cast<unsigned char>(word[0]))) return false;
    const double n = std::atof(word.c_str());
    if (n >= 1.2 && n <= 2.6) r.fields["height"] = std::to_string(n);
    else if (n >= 120 && n <= 260) r.fields["height"] = std::to_string(n / CENTIMETRES);
    else if (n >= 18 && n <= 90) r.fields["age"] = std::to_string(static_cast<int>(n));
    else return false;
    return true;
}

void split_into(const char *list, std::vector<std::string> &out) {
    std::string one;
    for (const char *c = list;; ++c) {
        if (*c && *c != ',') { one += *c; continue; }
        out.push_back(one);
        one.clear();
        if (!*c) return;
    }
}

std::string quoted(const std::string &s) { return "\"" + s + "\""; }

void take(const Word &w, Reading &r) {
    switch (w.means) {
    /* a number said the age exactly: "30 years old" is not old */
    case Means::FIELD:     if (std::string(w.key) == "age") r.fields.emplace(w.key, w.value); else r.fields[w.key] = w.value; break;
    case Means::OLD_MAN:   r.fields["gender"] = "\"male\""; r.fields.emplace("age", "72"); break;
    case Means::OLD_WOMAN: r.fields["gender"] = "\"female\""; r.fields.emplace("age", "72"); break;
    case Means::SIZE:      r.size = std::atof(w.value); r.size_at = r.at; break;
    case Means::COLOUR:    r.colour = w.value; break;
    case Means::HAIR_WORD:
        if (r.size > 0 && r.size < 1 && r.at - r.size_at <= REACH) { r.fields["hair"] = quoted("short04"); r.size = 0; }
        if (!r.colour.empty()) r.fields["hair_color"] = quoted(r.colour);
        r.colour.clear();
        break;
    case Means::THING:
        if (!r.colour.empty()) r.fields[std::string(w.key) == "beard" ? "beard_color" : "hair_color"] = quoted(r.colour);
        r.colour.clear();
        r.fields[w.key] = quoted(w.value);
        break;
    case Means::WEAR:      r.wear.emplace_back(w.value, r.colour); r.colour.clear(); break;
    case Means::ROLE:      split_into(w.value, r.role); break;
    }
}

uint32_t hash_of(const std::string &s) {
    uint32_t h = 2166136261u;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 16777619u;
    return h;
}

/* The cut made for women where the catalogue has one. */
std::string cut_for(const std::string &item, bool woman) {
    const std::string female = item + "_female";
    return woman && find_item(Kind::CLOTHES, female) ? female : item;
}

/* What was named, else what the role wears. */
std::vector<std::string> worn_by(const Reading &r, bool woman) {
    if (r.wear.empty()) return r.role;
    std::vector<std::string> out;
    for (const auto &w : r.wear) out.push_back(cut_for(w.first, woman) + (w.second.empty() ? "" : "_" + w.second));
    return out;
}

/* A role dresses only who was not dressed by name. */
std::string json_of(Reading &r, const std::vector<std::string> &words) {
    const bool woman = r.fields.count("gender") && r.fields.at("gender") == "\"female\"";
    if (r.size > 0 && !r.fields.count("height")) {
        r.fields["height"] = std::to_string(r.size * (woman ? AVERAGE_FEMALE : AVERAGE_MALE));
    }
    const std::vector<std::string> worn = worn_by(r, woman);
    if (!worn.empty()) {
        std::string list;
        for (const std::string &item : worn) list += (list.empty() ? "" : ",") + quoted(item);
        r.fields["clothes"] = "[" + list + "]";
    }
    std::string said;        /* not the punctuation: "a man." is "a man" */
    for (const std::string &word : words) said += word + " ";
    r.fields.emplace("seed", std::to_string(hash_of(said) % SEEDS));
    std::string out;
    for (const auto &field : r.fields) out += (out.empty() ? "{" : ",") + quoted(field.first) + ":" + field.second;
    return out + "}";
}

} // namespace

Description describe(const std::string &sentence) {
    Description out;
    Reading r;
    const std::vector<std::string> words = words_of(lower(sentence));
    for (const std::string &word : words) {
        ++r.at;
        if (read_number(word, r)) continue;
        bool known = false;
        for (const Word &w : WORDS)        /* "Asiatin" says both origin and gender */
            if (listed(w.aliases, word)) { take(w, r); known = true; }
        if (!known && !listed(FILLERS, word)) out.ignored.push_back(word);
    }
    // "a woman with blond hair" is read above; "eine Blonde" leaves the colour over
    if (!r.colour.empty() && !r.fields.count("hair_color")) r.fields["hair_color"] = quoted(r.colour);
    if (r.fields.count("beard")) r.fields.emplace("gender", "\"male\"");
    out.human = json_of(r, words);
    return out;
}

} // namespace daihuman
