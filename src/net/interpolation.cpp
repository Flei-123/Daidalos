#include "interpolation.hpp"

#include <algorithm>
#include <cmath>

namespace dainet {
namespace {

const double KEEP_SECONDS = 1.0;
const double MAX_EXTRAPOLATION = 0.1;   // three lost snapshots; then it stands
// How fast the shown moment may drift from the clock to follow the line.
const double MAX_TIME_WARP = 0.05;
const double RESYNC_SECONDS = 0.5;      // further off than this is a jump, not drift
const double OFFSET_SMOOTHING = 0.05;

Pose blend(const Pose &a, const Pose &b, float t) {
    Pose out;
    for (int i = 0; i < 3; ++i) out.pos[i] = a.pos[i] + (b.pos[i] - a.pos[i]) * t;
    float dot = 0;
    for (int i = 0; i < 4; ++i) dot += a.rot[i] * b.rot[i];
    const float sign = dot < 0 ? -1.0f : 1.0f;      // the short way round
    float length = 0;
    for (int i = 0; i < 4; ++i) {
        out.rot[i] = a.rot[i] + (b.rot[i] * sign - a.rot[i]) * t;
        length += out.rot[i] * out.rot[i];
    }
    for (float &v : out.rot) v /= std::sqrt(length > 0 ? length : 1);
    return out;
}

}  // namespace

void Track::push(double time, const Pose &pose) {
    auto at = samples_.end();
    while (at != samples_.begin() && (at - 1)->time > time) --at;
    if (at != samples_.begin() && (at - 1)->time == time) return;
    samples_.insert(at, Sample{ time, pose });
    while (samples_.size() > 2 && samples_.back().time - samples_.front().time > KEEP_SECONDS) samples_.pop_front();
}

bool Track::sample(double time, Pose *out) const {
    if (samples_.empty()) return false;
    if (time <= samples_.front().time || samples_.size() == 1) {
        *out = samples_.front().pose;
        return true;
    }
    size_t next = 1;
    while (next + 1 < samples_.size() && samples_[next].time < time) ++next;
    const Sample &a = samples_[next - 1], &b = samples_[next];
    const double until = std::min(time, b.time + MAX_EXTRAPOLATION);
    Pose pose = blend(a.pose, b.pose, (float)((until - a.time) / (b.time - a.time)));
    if (time > b.time) std::copy(b.pose.rot, b.pose.rot + 4, pose.rot);
    *out = pose;
    return true;
}

void Playback::arrived(double sender_time, double local_time) {
    const double seen = sender_time - local_time;
    if (!started_ || std::fabs(seen - offset_) > RESYNC_SECONDS) {
        offset_ = seen;
        local_ = local_time;
        time_ = sender_time - delay_;
        started_ = true;
        return;
    }
    offset_ += (seen - offset_) * OFFSET_SMOOTHING;
}

void Playback::update(double dt) {
    local_ += dt;
    if (!started_) return;
    const double behind = local_ + offset_ - delay_ - (time_ + dt);
    if (std::fabs(behind) > RESYNC_SECONDS) {
        time_ += dt + behind;
        return;
    }
    const double warp = dt * MAX_TIME_WARP;
    time_ += dt + std::max(-warp, std::min(warp, behind));
}

}  // namespace dainet
