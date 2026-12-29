#include "search.hpp"

#include <algorithm>
#include <cmath>

namespace daimotion {

namespace {

const size_t kStem = 4;                 /* letters two words must share to be related */
const double kNameWeight = 1.5;

const char *const kStop[] = { "a",   "an",  "the", "and", "or",  "of",   "to",  "in",   "on",  "with", "is",  "his",
                              "her", "der", "die", "das", "ein", "eine", "und", "oder", "mit", "auf",  "im",  "sich",
                              "er",  "sie", "es",  "zu",  "von", "den",  "dem", "man",  "someone", "somebody", "person",
                              "jemand", "figur", "figure", "einen", "einem", "einer", "seine", "seinen", "his" };

/* Lower case, umlauts written out, one word per entry. */
std::vector<std::string> words(const std::string &text) {
    std::vector<std::string> out(1);
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = text[i];
        if (c == 0xC3 && i + 1 < text.size()) {
            const unsigned char d = text[++i] | 0x20;
            out.back() += d == 0xA4 ? "ae" : d == 0xB6 ? "oe" : d == 0xBC ? "ue" : "ss";
        } else if (std::isalpha(c)) {
            out.back() += static_cast<char>(std::tolower(c));
        } else if (!out.back().empty()) {
            out.push_back("");
        }
    }
    if (out.back().empty()) out.pop_back();
    return out;
}

bool stop(const std::string &w) {
    return std::any_of(std::begin(kStop), std::end(kStop), [&](const char *s) { return w == s; });
}

/* 1 for the same word, less for a shared stem ("walks", "walking"). */
double likeness(const std::string &a, const std::string &b) {
    if (a == b) return 1;
    size_t same = 0;
    while (same < a.size() && same < b.size() && a[same] == b[same]) ++same;
    const size_t shorter = std::min(a.size(), b.size());
    if (same >= kStem && same + 2 >= shorter) return 0.8;
    if (shorter >= kStem && (a.find(b) != std::string::npos || b.find(a) != std::string::npos)) return 0.5;
    return 0;
}

double best_of(const std::string &word, const std::vector<std::string> &in) {
    double best = 0;
    for (const std::string &w : in) best = std::max(best, likeness(word, w));
    return best;
}

} // namespace

std::vector<Entry> search(const std::vector<Entry> &library, const std::string &query, size_t limit) {
    std::vector<std::string> asked;
    for (const std::string &w : words(query))
        if (!stop(w)) asked.push_back(w);
    std::vector<std::vector<std::string>> names, tags;
    for (const Entry &e : library) {
        names.push_back(words(e.name));
        tags.push_back(words(e.words_en + " " + e.words_de));
    }
    std::vector<std::pair<double, size_t>> scored(library.size());
    for (size_t i = 0; i < library.size(); ++i) scored[i] = { 0, i };
    for (const std::string &word : asked) {
        size_t carriers = 0;
        std::vector<double> hit(library.size(), 0);
        for (size_t i = 0; i < library.size(); ++i) {
            hit[i] = std::max(kNameWeight * best_of(word, names[i]), best_of(word, tags[i]));
            if (hit[i] > 0) ++carriers;
        }
        /* A rare word ("valve") says more than a common one ("walk"). */
        const double weight = std::log(1.0 + static_cast<double>(library.size()) / (1.0 + carriers));
        for (size_t i = 0; i < library.size(); ++i) scored[i].first += weight * hit[i];
    }
    /* Among equals the one with fewer other words is the more exact. */
    for (size_t i = 0; i < library.size(); ++i)
        if (scored[i].first > 0) scored[i].first -= 0.001 * (names[i].size() * 3 + tags[i].size());
    std::stable_sort(scored.begin(), scored.end(),
                     [](const std::pair<double, size_t> &a, const std::pair<double, size_t> &b) { return a.first > b.first; });
    std::vector<Entry> out;
    for (size_t i = 0; i < scored.size() && out.size() < limit && scored[i].first > 0; ++i)
        out.push_back(library[scored[i].second]);
    return out;
}

} // namespace daimotion
