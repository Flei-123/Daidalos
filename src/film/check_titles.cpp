#include "check_titles.hpp"

#include "title/layout.hpp"
#include "title/motion.hpp"

#include <algorithm>
#include <cstdio>

namespace daifilm {
namespace {

const double SHORTEST_READ = 0.4, SECONDS_PER_WORD = 0.25;
const float EDGE_SLACK = 1.0f;          // pixels: anti-aliasing may touch the border

std::string quoted(const Title &title) {
    std::string text = title.rows.front();
    for (size_t i = 1; i < title.rows.size(); ++i) text += " " + title.rows[i];
    if (text.size() > 40) text = text.substr(0, text.find_last_not_of(' ', 36) + 1) + "...";
    return "'" + text + "'";
}

// The ends and the middle of [from, to), and every key that moves or sizes a title.
std::vector<double> moments(const Film &film, const Title &title, double from, double to) {
    std::vector<double> times{ from, (from + to) / 2, to - 1.0 / film.fps };
    const TitleStyle &s = title.style;
    for (const Track *track : { &s.x, &s.y, &s.size, &s.tracking })
        for (const Key &key : track->keys)
            if (title.start + key.time > from && title.start + key.time < to) times.push_back(title.start + key.time);
    return times;
}

class TitleJudge {
public:
    TitleJudge(const Film &film, const std::string &project, Report &report, std::string *error)
        : film_(film), fonts_(project), report_(report), error_(error) {}

    bool inside(const Title &title) {
        Layout layout;
        for (double time : moments(film_, title, title.start, title.end)) {
            if (!at(title, time, &layout)) return false;
            const Box &b = layout.block;
            if (b.empty() || (b.left >= -EDGE_SLACK && b.top >= -EDGE_SLACK && b.right <= film_.width + EDGE_SLACK &&
                              b.bottom <= film_.height + EDGE_SLACK))
                continue;
            add(title, time, "the title " + quoted(title) + " reaches outside the picture");
            break;
        }
        return true;
    }

    bool apart(const Title &first, const Title &second) {
        const double from = std::max(first.start, second.start), to = std::min(first.end, second.end);
        if (to - from < 1.0 / film_.fps - 1e-6) return true;
        Layout a, b;
        for (double time : moments(film_, first, from, to)) {
            if (!at(first, time, &a)) return false;
            const std::vector<Box> rows = a.rows;       // the next layout may drop the font
            if (!at(second, time, &b)) return false;
            for (const Box &one : rows)
                for (const Box &other : b.rows)
                    if (one.meets(other)) {
                        add(first, time, "the titles " + quoted(first) + " and " + quoted(second) + " overlap");
                        return true;
                    }
        }
        return true;
    }

    bool readable(const Title &title) {
        Layout layout;
        if (!at(title, title.start, &layout)) return false;
        const int words = (int)layout.words.size();
        const double shown = readable_seconds(title, words);
        const double needed = std::max(SHORTEST_READ, words * SECONDS_PER_WORD);
        if (shown >= needed - 1e-6) return true;
        char text[160];
        std::snprintf(text, sizeof(text), " stands whole for %.2f s, %d word(s) need %.2f s to be read",
                      std::max(0.0, shown), words, needed);
        add(title, title.start, "the title " + quoted(title) + text);
        return true;
    }

private:
    bool at(const Title &title, double time, Layout *out) {
        return lay_out(title, time - title.start, film_.width, film_.height, fonts_, out, error_);
    }
    void add(const Title &title, double time, const std::string &message) {
        report_.add("title", film_.shots[film_.shot_at(title.start)].name, time,
                    "line " + std::to_string(title.line) + ": " + message);
    }

    const Film &film_;
    FontCache fonts_;
    Report &report_;
    std::string *error_;
};

}  // namespace

bool judge_titles(const Film &film, const std::string &project, Report &report, std::string *error) {
    TitleJudge judge(film, project, report, error);
    for (size_t i = 0; i < film.titles.size(); ++i) {
        const Title &title = film.titles[i];
        if (!judge.inside(title) || !judge.readable(title)) return false;
        for (size_t k = i + 1; k < film.titles.size(); ++k)
            if (!judge.apart(title, film.titles[k])) return false;
    }
    return true;
}

}  // namespace daifilm
