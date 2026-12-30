#include "reliable.hpp"

namespace dainet {
namespace {

const size_t MAX_WAITING = 512;
const size_t SEND_WINDOW = 16;
const double RESEND_SECONDS = 0.25;     // above the round trip of a slow line

}  // namespace

bool Reliable::queue(const Event &event) {
    if (waiting_.size() >= MAX_WAITING) return false;
    waiting_.push_back(Waiting{ next_++, event, -RESEND_SECONDS });
    return true;
}

std::vector<std::pair<uint32_t, Event>> Reliable::due(double now) {
    std::vector<std::pair<uint32_t, Event>> out;
    for (size_t i = 0; i < waiting_.size() && i < SEND_WINDOW; ++i) {
        Waiting &w = waiting_[i];
        if (now - w.sent < RESEND_SECONDS) continue;
        w.sent = now;
        out.emplace_back(w.seq, w.event);
    }
    return out;
}

void Reliable::acknowledged(uint32_t up_to) {
    while (!waiting_.empty() && waiting_.front().seq <= up_to) waiting_.pop_front();
}

bool Reliable::accept(uint32_t seq) {
    if (seq != accepted_ + 1) return false;
    accepted_ = seq;
    return true;
}

}  // namespace dainet
