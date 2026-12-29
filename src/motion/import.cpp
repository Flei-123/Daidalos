#include "api.hpp"

namespace daimotion {

namespace {

const double kShortestLoop = 1.0;   /* seconds */

/* "Walk_Fwd_Loop" -> "walk_fwd": names are lower case, loops say so themselves. */
std::string tidy(const std::string &name, bool *says_loop) {
    std::string out;
    for (unsigned char c : name) out += std::isalnum(c) ? static_cast<char>(std::tolower(c)) : '_';
    const std::string suffix = "_loop";
    *says_loop = out.size() > suffix.size() && out.compare(out.size() - suffix.size(), suffix.size(), suffix) == 0;
    if (*says_loop) out.resize(out.size() - suffix.size());
    return out;
}

} // namespace

bool import_file(const std::string &path, const Import &how, std::vector<Imported> &done, std::string *err) {
    std::vector<Source> sources;
    if (!read_sources(path, how.clip, sources, err)) return false;
    if (!how.entry.name.empty() && sources.size() > 1) {
        *err = path + " holds several motions: give `clip` to name one";
        return false;
    }
    const std::string folder = how.folder.empty() ? user_library() : how.folder;
    for (const Source &source : sources) {
        bool says_loop = false;
        const std::string from_file = tidy(source.name, &says_loop);
        Loop loop = how.loop == Loop::AUTO && says_loop ? Loop::YES : how.loop;
        const bool windowed = how.to > how.from || how.search_loop;
        Motion motion;
        /* A window is cut before the travel is taken out, so it is measured on itself. */
        if (!convert(source, windowed ? Loop::NO : loop, motion, err)) return false;
        if (how.to > how.from) cut(motion, how.from, how.to);
        if (how.search_loop) find_loop(motion, kShortestLoop);
        else if (windowed && loop == Loop::YES) find_loop(motion, motion.duration() * 0.7);
        Entry entry = how.entry;
        if (entry.name.empty()) entry.name = from_file;
        motion.name = entry.name;
        if (!add_to_library(folder, motion, entry, err)) return false;
        done.push_back({ entry.name, check_motion(motion) });
    }
    return true;
}

} // namespace daimotion
