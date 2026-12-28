// CLDR cardinal rules (unicode.org/cldr) for the languages a small studio ships.
#include "dai_loc.h"

#include <cmath>

namespace dailoc {
namespace {

enum Rule { ONE_IS_1, ONE_BELOW_2, EAST_SLAVIC, POLISH, CZECH, NONE };

Rule rule_of(const std::string &language) {
    const std::string l = language.substr(0, language.find('-'));
    if (l == "fr" || l == "pt") return ONE_BELOW_2;
    if (l == "ru" || l == "uk") return EAST_SLAVIC;
    if (l == "pl") return POLISH;
    if (l == "cs" || l == "sk") return CZECH;
    if (l == "ja" || l == "zh" || l == "ko" || l == "vi" || l == "th" || l == "id") return NONE;
    return ONE_IS_1;
}

}  // namespace

const char *plural_category(const std::string &language, double count) {
    const double n = std::fabs(count);
    const bool whole = n == std::floor(n);
    const long long i = (long long)n, ten = i % 10, hundred = i % 100;
    const bool few = ten >= 2 && ten <= 4 && !(hundred >= 12 && hundred <= 14);
    switch (rule_of(language)) {
    case ONE_IS_1: return whole && i == 1 ? "one" : "other";
    case ONE_BELOW_2: return n < 2 ? "one" : "other";
    case EAST_SLAVIC: return !whole ? "other" : ten == 1 && hundred != 11 ? "one" : few ? "few" : "many";
    case POLISH: return !whole ? "other" : i == 1 ? "one" : few ? "few" : "many";
    case CZECH: return !whole ? "many" : i == 1 ? "one" : i >= 2 && i <= 4 ? "few" : "other";
    case NONE: break;
    }
    return "other";
}

std::vector<std::string> plural_categories(const std::string &language) {
    switch (rule_of(language)) {
    case EAST_SLAVIC:
    case POLISH: return { "one", "few", "many" };
    case CZECH: return { "one", "few", "other" };
    case NONE: return { "other" };
    default: return { "one", "other" };
    }
}

}  // namespace dailoc
