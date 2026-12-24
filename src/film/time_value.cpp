#include "time_value.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace daifilm {
namespace {

bool unit_seconds(const char *unit, size_t length, const Clock &clock, double number, double *out,
                  std::string *why) {
    const auto is = [&](const char *name) { return std::strlen(name) == length && !std::strncmp(unit, name, length); };
    if (!length || is("s")) { *out = number; return true; }
    if (is("%")) {
        if (clock.length < 0) { *why = "'%' needs a block with a known length"; return false; }
        *out = clock.length * number / 100.0;
        return true;
    }
    if (is("beat") || is("bar")) {
        if (clock.bpm <= 0) { *why = "beats and bars need a 'tempo' line before them"; return false; }
        const double beats = is("bar") ? number * clock.beats_per_bar : number;
        *out = beats * 60.0 / clock.bpm;
        return true;
    }
    *why = "unknown time unit (s, beat, bar, %)";
    return false;
}

}  // namespace

bool parse_time(const std::string &text, const Clock &clock, double *seconds, std::string *why) {
    const char *at = text.c_str();
    double total = 0, sign = 1;
    while (true) {
        double term = 0;
        if (!std::strncmp(at, "end", 3)) {
            if (clock.length < 0) { *why = "'end' needs a block with a known length"; return false; }
            term = clock.length;
            at += 3;
        } else {
            char *after = nullptr;
            const double number = std::strtod(at, &after);
            if (after == at || !std::isfinite(number)) { *why = "'" + text + "' is not a time"; return false; }
            at = after;
            size_t length = std::strcspn(at, "+-");
            if (!unit_seconds(at, length, clock, number, &term, why)) return false;
            at += length;
        }
        total += sign * term;
        if (!*at) break;
        if (*at != '+' && *at != '-') { *why = "'" + text + "' is not a time"; return false; }
        sign = *at == '-' ? -1 : 1;
        ++at;
    }
    *seconds = total;
    return true;
}

}  // namespace daifilm
