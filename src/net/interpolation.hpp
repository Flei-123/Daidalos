// Smooth motion out of uneven arrivals: poses are kept with the sender's time
// and shown a little in the past.
#ifndef DAI_NET_INTERPOLATION_HPP
#define DAI_NET_INTERPOLATION_HPP

#include "protocol.hpp"

#include <deque>

namespace dainet {

class Track {
public:
    void push(double time, const Pose &pose);      // any order, doubles are dropped
    // The pose at `time`; carries on for a short while past the newest one.
    bool sample(double time, Pose *out) const;
    void clear() { samples_.clear(); }

private:
    struct Sample { double time; Pose pose; };
    std::deque<Sample> samples_;
};

// The moment of a remote sender that is on screen.
class Playback {
public:
    explicit Playback(double delay = 0) : delay_(delay) {}
    void arrived(double sender_time, double local_time);
    void update(double dt);             // once per tick
    double time() const { return time_; }
    bool started() const { return started_; }

private:
    double delay_;
    double offset_ = 0;                 // sender clock minus local clock, smoothed
    double local_ = 0;
    double time_ = 0;
    bool started_ = false;
};

}  // namespace dainet

#endif
