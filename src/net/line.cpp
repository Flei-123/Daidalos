// Delay, jitter and loss put onto a transport, from a seed: tests see the same
// bad line every run.
#include "transport.hpp"

#include <map>
#include <random>

namespace dainet {
namespace {

class BadLine : public Transport {
public:
    BadLine(std::unique_ptr<Transport> inner, const Line &line)
        : inner_(std::move(inner)), line_(line), random_(line.seed) {}

    void send(const Address &to, const std::vector<uint8_t> &bytes) override { inner_->send(to, bytes); }
    uint16_t port() const override { return inner_->port(); }

    bool receive(double now, Datagram *out) override {
        Datagram arrived;
        while (inner_->receive(now, &arrived)) {
            if (chance() < line_.loss) continue;
            const double wait = line_.delay + line_.jitter * (2 * chance() - 1);
            held_.emplace(now + (wait > 0 ? wait : 0), std::move(arrived));
        }
        // Half a millisecond of slack: the clock is a sum of tick lengths.
        if (held_.empty() || held_.begin()->first > now + 0.0005) return false;
        *out = std::move(held_.begin()->second);
        held_.erase(held_.begin());
        return true;
    }

private:
    double chance() { return std::uniform_real_distribution<double>(0, 1)(random_); }

    std::unique_ptr<Transport> inner_;
    Line line_;
    std::mt19937 random_;
    std::multimap<double, Datagram> held_;     // by the time it is due
};

}  // namespace

std::unique_ptr<Transport> with_line(std::unique_ptr<Transport> inner, const Line &line) {
    if (!inner || line.clean()) return inner;
    return std::unique_ptr<Transport>(new BadLine(std::move(inner), line));
}

}  // namespace dainet
