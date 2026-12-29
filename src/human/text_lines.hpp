// The published files are plain text, thousands of short lines of numbers. This
// walks them without copying a line.
#ifndef DAI_HUMAN_TEXT_LINES_HPP
#define DAI_HUMAN_TEXT_LINES_HPP

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace daihuman {

/* Calls fn(begin, end) for every line that is not empty and no comment. */
template <class Fn> void for_lines(const std::vector<uint8_t> &file, const Fn &fn) {
    const char *at = reinterpret_cast<const char *>(file.data()), *end = at + file.size();
    while (at < end) {
        const char *stop = static_cast<const char *>(std::memchr(at, '\n', size_t(end - at)));
        const char *next = stop ? stop + 1 : end;
        if (!stop) stop = end;
        while (at < stop && (*at == ' ' || *at == '\t')) ++at;
        while (stop > at && (stop[-1] == '\r' || stop[-1] == ' ' || stop[-1] == '\t')) --stop;
        if (at < stop && *at != '#') fn(at, stop);
        at = next;
    }
}

/* The words of one line. */
class Words {
public:
    Words(const char *begin, const char *end) : at_(begin), end_(end) {}
    std::string next() {
        while (at_ < end_ && space()) ++at_;
        const char *from = at_;
        while (at_ < end_ && !space()) ++at_;
        return std::string(from, at_);
    }
    double number() { return std::strtod(next().c_str(), nullptr); }
    std::string rest() {
        while (at_ < end_ && space()) ++at_;
        return std::string(at_, end_);
    }
    bool done() {
        while (at_ < end_ && space()) ++at_;
        return at_ == end_;
    }

private:
    bool space() const { return *at_ == ' ' || *at_ == '\t'; }
    const char *at_, *end_;
};

} // namespace daihuman

#endif
