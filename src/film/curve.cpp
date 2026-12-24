#include "curve.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

// Slope at key i that keeps a cubic monotone between its neighbours
// (Fritsch-Carlson), so a camera never swings past a key. The ends stand still.
float slope(const std::vector<double> &t, const std::vector<float> &v, size_t i) {
    if (i == 0 || i + 1 == t.size()) return 0;
    const float before = (v[i] - v[i - 1]) / (float)(t[i] - t[i - 1]);
    const float after = (v[i + 1] - v[i]) / (float)(t[i + 1] - t[i]);
    if (before * after <= 0) return 0;
    const float w1 = (float)(2 * (t[i + 1] - t[i]) + (t[i] - t[i - 1]));
    const float w2 = (float)((t[i + 1] - t[i]) + 2 * (t[i] - t[i - 1]));
    return (w1 + w2) / (w1 / before + w2 / after);
}

float hermite(const std::vector<double> &t, const std::vector<float> &v, size_t i, double time) {
    const float h = (float)(t[i + 1] - t[i]);
    const float u = (float)((time - t[i]) / h), u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * v[i] + (u3 - 2 * u2 + u) * h * slope(t, v, i) +
           (-2 * u3 + 3 * u2) * v[i + 1] + (u3 - u2) * h * slope(t, v, i + 1);
}

// IN and OUT bend the time of the whole track, the values stay linear.
double bent_time(Ease ease, const std::vector<double> &t, double time) {
    const double length = t.back() - t.front();
    const double u = length > 0 ? std::min(1.0, std::max(0.0, (time - t.front()) / length)) : 0;
    if (ease == Ease::IN) return t.front() + length * u * u;
    if (ease == Ease::OUT) return t.front() + length * (1 - (1 - u) * (1 - u));
    return time;
}

size_t segment(const std::vector<double> &t, double time) {
    size_t i = 0;
    while (i + 2 < t.size() && time >= t[i + 1]) ++i;
    return i;
}

}  // namespace

bool key_numbers(const Key &key, const NodePlace &place, std::vector<float> *out) {
    if (!key.value.follows_node) {
        *out = key.value.numbers;
        return !out->empty();
    }
    float at[3] = { 0, 0, 0 };
    if (!place || !place(key.value.word, at)) return false;
    out->assign(at, at + 3);
    for (size_t i = 0; i < key.value.numbers.size() && i < 3; ++i) (*out)[i] += key.value.numbers[i];
    return true;
}

bool sample_track(const Track &track, double time, const NodePlace &place, std::vector<float> *out) {
    std::vector<std::vector<float>> values(track.keys.size());
    std::vector<double> times;
    for (size_t k = 0; k < track.keys.size(); ++k) {
        if (!key_numbers(track.keys[k], place, &values[k]) || values[k].size() != values[0].size()) return false;
        times.push_back(track.keys[k].time);
    }
    if (values.empty()) return false;
    if (values.size() == 1 || time <= times.front()) { *out = values.front(); return true; }
    if (time >= times.back()) { *out = values.back(); return true; }
    const double at = bent_time(track.ease, times, time);
    const size_t i = segment(times, at);
    out->resize(values[0].size());
    for (size_t c = 0; c < out->size(); ++c) {
        std::vector<float> v;
        for (const std::vector<float> &value : values) v.push_back(value[c]);
        const float u = (float)((at - times[i]) / (times[i + 1] - times[i]));
        (*out)[c] = track.ease == Ease::HOLD     ? v[i]
                    : track.ease == Ease::SMOOTH ? hermite(times, v, i, at)
                                                 : v[i] + (v[i + 1] - v[i]) * u;
    }
    return true;
}

const std::string &sample_word(const Track &track, double time) {
    size_t i = 0;
    while (i + 1 < track.keys.size() && time >= track.keys[i + 1].time - 1e-6) ++i;
    return track.keys[i].value.word;
}

float pulse_level(const Pulse &pulse, double time) {
    float level = 0;
    for (double t : pulse.times) {
        const double since = time - t;
        if (since < -pulse.attack - 1e-6) continue;
        level += since < 0 ? (float)(1 + since / pulse.attack) : (float)std::exp(-std::max(0.0, since) / pulse.decay);
    }
    return level;
}

}  // namespace daifilm
