// loc.check: what the sources ask for against what the tables hold.
#include "dai_loc.h"

#include <regex>

namespace dailoc {
namespace {

const std::string SOUND = ".sound";
const char *const FORMS[] = { "zero", "one", "two", "few", "many", "other" };

struct Place { std::string file; int line = 0; };

struct Usage {
    std::map<std::string, Place> keys;          // first use
    std::map<std::string, Place> spoken;        // kit.say: needs a recording
    std::vector<std::string> prefixes;          // "@sound." + name
};

// The key without a plural form or ".sound".
std::string base_of(const std::string &key) {
    const size_t dot = key.rfind('.');
    if (dot == std::string::npos) return key;
    const std::string tail = key.substr(dot + 1);
    if (tail == SOUND.substr(1)) return key.substr(0, dot);
    for (const char *form : FORMS)
        if (tail == form) return key.substr(0, dot);
    return key;
}

template <typename Found>
void each_match(const std::string &line, const std::regex &pattern, const Found &found) {
    for (std::sregex_iterator it(line.begin(), line.end(), pattern), end; it != end; ++it) found(*it);
}

void scan_line(const std::string &line, const Place &place, Usage *usage, std::vector<Finding> *out) {
    static const std::regex KEY(R"RE((?:["'=]|textstr\s+)@([A-Za-z][\w.\-]*))RE");
    static const std::regex SAID(R"RE(kit\.say\(\s*["']@([\w.\-]+)["'])RE");
    static const std::regex HARD(
        R"RE((?:\b(?:text|title|label|caption|hint|locked|open|close)\s*:\s*|kit\.(?:caption|note|say)\(\s*)(["'])([^"'@]*[A-Za-z]{2}[^"']*)\1)RE");
    static const std::regex SCENE(R"RE(^\s*textstr\s+([^@\s].*[A-Za-z]{2}.*))RE");
    each_match(line, KEY, [&](const std::smatch &m) {
        const std::string key = m[1];
        if (key.back() == '.') usage->prefixes.push_back(key);
        else usage->keys.emplace(key, place);
    });
    each_match(line, SAID, [&](const std::smatch &m) { usage->spoken.emplace(m[1], place); });
    auto hard = [&](const std::string &words) {
        out->push_back({ "hardcoded", "", "", place.file, place.line, words });
    };
    each_match(line, HARD, [&](const std::smatch &m) { hard(m[2]); });
    each_match(line, SCENE, [&](const std::smatch &m) { hard(m[1]); });
}

Usage scan(const std::vector<Source> &sources, std::vector<Finding> *out) {
    Usage usage;
    for (const Source &source : sources) {
        size_t start = 0;
        for (int line = 1; start < source.text.size(); ++line) {
            size_t end = source.text.find('\n', start);
            if (end == std::string::npos) end = source.text.size();
            const std::string text = source.text.substr(start, end - start);
            const size_t first = text.find_first_not_of(" \t");
            const bool comment = first != std::string::npos &&
                (text.compare(first, 2, "//") == 0 || text.compare(first, 2, "/*") == 0 || text[first] == '*');
            if (!comment) scan_line(text, { source.path, line }, &usage, out);
            start = end + 1;
        }
    }
    return usage;
}

bool has_text(const Words &words, const std::string &key) {
    if (words.count(key)) return true;
    for (const char *form : FORMS)
        if (words.count(key + "." + form)) return true;
    return false;
}

std::set<std::string> placeholders(const std::string &text) {
    static const std::regex NAME(R"(\{(\w+)\})");
    std::set<std::string> out;
    each_match(text, NAME, [&](const std::smatch &m) { out.insert(m[1]); });
    return out;
}

bool used(const Usage &usage, const std::string &key) {
    if (usage.keys.count(key) || usage.keys.count(base_of(key))) return true;
    for (const std::string &prefix : usage.prefixes)
        if (key.compare(0, prefix.size(), prefix) == 0) return true;
    return false;
}

void check_used(const CheckInput &input, const Usage &usage, std::vector<Finding> *out) {
    for (const auto &table : input.tables) {
        Words engine;
        std::string error;
        if (builtin_table(table.first)) parse_table(builtin_table(table.first), &engine, nullptr, &error);
        for (const auto &use : usage.keys)
            if (!has_text(table.second, use.first) && !has_text(engine, use.first))
                out->push_back({ "missing", use.first, table.first, use.second.file, use.second.line, "" });
        for (const auto &use : usage.spoken)
            if (!table.second.count(use.first + SOUND))
                out->push_back({ "recording", use.first, table.first, use.second.file, use.second.line,
                                 "no " + use.first + SOUND });
    }
}

// Every key one language has: the others must have it too, with the same placeholders.
void check_tables(const CheckInput &input, const Usage &usage, std::vector<Finding> *out) {
    std::map<std::string, std::set<std::string>> keys;     // key -> placeholders of its first table
    std::set<std::string> plurals;
    for (const auto &table : input.tables)
        for (const auto &entry : table.second) {
            const std::string base = base_of(entry.first);
            const bool sound = entry.first == base + SOUND;
            if (base != entry.first && !sound) plurals.insert(base);
            else keys.emplace(entry.first, placeholders(entry.second));
        }
    for (const auto &table : input.tables) {
        const std::string &language = table.first;
        for (const auto &key : keys) {
            const auto found = table.second.find(key.first);
            const bool sound = base_of(key.first) + SOUND == key.first;
            if (found == table.second.end())
                out->push_back({ sound ? "recording" : "missing", key.first, language, "", 0, "" });
            else if (sound && input.sound_banks.find("\"" + found->second + "\"") == std::string::npos)
                out->push_back({ "recording", key.first, language, "", 0, "no sound " + found->second });
            else if (!sound && placeholders(found->second) != key.second)
                out->push_back({ "placeholders", key.first, language, "", 0, found->second });
        }
        for (const std::string &base : plurals)
            for (const std::string &form : plural_categories(language))
                if (!table.second.count(base + "." + form))
                    out->push_back({ "plural", base + "." + form, language, "", 0, "" });
    }
    std::set<std::string> unused;
    for (const auto &table : input.tables)
        for (const auto &entry : table.second)
            if (!used(usage, entry.first) && entry.first.compare(0, 3, "ui.") != 0) unused.insert(entry.first);
    for (const std::string &key : unused) out->push_back({ "unused", key, "", "", 0, "" });
}

}  // namespace

std::vector<Finding> check(const CheckInput &input) {
    std::vector<Finding> out;
    const Usage usage = scan(input.sources, &out);
    check_used(input, usage, &out);
    check_tables(input, usage, &out);
    return out;
}

}  // namespace dailoc
