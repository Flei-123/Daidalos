// Collects what film.check finds.
#ifndef DAI_FILM_CHECK_REPORT_HPP
#define DAI_FILM_CHECK_REPORT_HPP

#include "check.hpp"

#include <string>
#include <vector>

namespace daifilm {

// Findings that go on picture after picture become one with a span.
class Report {
public:
    Report(std::vector<Finding> *out, double step) : out_(out), step_(step) {}
    void add(const char *kind, const std::string &shot, double time, const std::string &message) {
        for (auto it = out_->rbegin(); it != out_->rend(); ++it)
            if (it->kind == kind && it->shot == shot && it->message == message && time - it->to <= step_ * 1.5) {
                it->to = time;
                return;
            }
        out_->push_back({ kind, shot, message, time, time });
    }

private:
    std::vector<Finding> *out_;
    double step_;
};

}  // namespace daifilm

#endif
