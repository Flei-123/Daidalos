#include "names.hpp"

#include <algorithm>

namespace daihuman {

namespace {

const size_t MOST_LISTED = 24;

/* Edits from one word to the other; a word that holds the other counts as close. */
size_t distance(const std::string &a, const std::string &b) {
    if (!a.empty() && b.find(a) != std::string::npos) return 1;
    std::vector<size_t> row(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) row[j] = j;
    for (size_t i = 1; i <= a.size(); ++i) {
        size_t corner = row[0];
        row[0] = i;
        for (size_t j = 1; j <= b.size(); ++j) {
            const size_t keep = corner + (a[i - 1] != b[j - 1]);
            corner = row[j];
            row[j] = std::min({ keep, row[j] + 1, row[j - 1] + 1 });
        }
    }
    return row[b.size()];
}

} // namespace

std::string unknown_name(const std::string &what, const std::string &name, const std::vector<std::string> &known) {
    std::string out = "unknown " + what + " '" + name + "'";
    const std::string *best = nullptr;
    size_t least = std::max<size_t>(3, name.size() / 2);
    for (const std::string &k : known) {
        const size_t d = distance(name, k);
        if (d < least) { least = d; best = &k; }
    }
    if (best) return out + ", did you mean '" + *best + "'? (human.options lists all)";
    out += ". Known: ";
    for (size_t i = 0; i < known.size() && i < MOST_LISTED; ++i) out += (i ? ", " : "") + known[i];
    return out + (known.size() > MOST_LISTED ? ", ... (human.options lists all)" : "");
}

} // namespace daihuman
