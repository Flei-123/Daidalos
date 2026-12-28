// The pseudo language: every text longer and accented, so clipped rows, missing glyphs and texts
// that never went through a table show up before anybody has translated.
#include "dai_loc.h"

#include <cstring>

namespace dailoc {
namespace {

constexpr double GROWTH = 0.35;     // German and French run about a third longer than English

const char *accented(char c) {
    static const char FROM[] = "aceinouyzACEINOUYZ";
    static const char *const TO[] = { "á", "ç", "é", "í", "ñ", "ö", "ü", "ý", "ž",
                                      "Å", "Ç", "É", "Í", "Ñ", "Ö", "Ü", "Ý", "Ž" };
    const char *found = c ? std::strchr(FROM, c) : nullptr;
    return found ? TO[found - FROM] : nullptr;
}

bool ends_with(const std::string &s, const std::string &end) {
    return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

}  // namespace

std::string pseudo_text(const std::string &text) {
    std::string out = "[";
    size_t letters = 0;
    char until = 0;                 // inside {..} or <..>, which code reads
    for (char c : text) {
        if (!until && c == '{') until = '}';
        if (!until && c == '<') until = '>';
        const char *other = until ? nullptr : accented(c);
        if (other) out += other;
        else out += c;
        if (!until) ++letters;
        if (until && c == until) until = 0;
    }
    const size_t extra = (size_t)(letters * GROWTH + 0.5);
    for (size_t i = 0; i < extra; ++i) out += i % 6 == 0 ? " " : "~";
    return out + "]";
}

std::string pseudo_table(const Words &words) {
    Words all, engine;
    std::string error;
    parse_table(builtin_table("en"), &engine, nullptr, &error);
    all = words;
    all.insert(engine.begin(), engine.end());
    std::string out = "daidalos-strings 1\nlang qps\nname Pseudo\n";
    for (const auto &entry : all) {
        // a sound's name is read by the mixer, not by a player
        std::string value = ends_with(entry.first, ".sound") ? entry.second : pseudo_text(entry.second);
        for (size_t at; (at = value.find('\n')) != std::string::npos;) value.replace(at, 1, "\\n");
        out += entry.first + " " + value + "\n";
    }
    return out;
}

}  // namespace dailoc
