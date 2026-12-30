// Events that must arrive, in order: resent until acknowledged.
#ifndef DAI_NET_RELIABLE_HPP
#define DAI_NET_RELIABLE_HPP

#include "protocol.hpp"

#include <deque>
#include <utility>
#include <vector>

namespace dainet {

class Reliable {
public:
    // false: the other side has not answered for too many events.
    bool queue(const Event &event);
    // The numbered events due to be sent at `now`.
    std::vector<std::pair<uint32_t, Event>> due(double now);
    void acknowledged(uint32_t up_to);
    // true: `seq` is the next one and is to be handled, exactly once.
    bool accept(uint32_t seq);
    uint32_t accepted() const { return accepted_; }     // what to acknowledge

private:
    struct Waiting { uint32_t seq; Event event; double sent; };
    std::deque<Waiting> waiting_;
    uint32_t next_ = 1;
    uint32_t accepted_ = 0;
};

}  // namespace dainet

#endif
