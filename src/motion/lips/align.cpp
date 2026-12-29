// Dynamic time warping of the synthesised reading onto the recording.
#include "features.hpp"

#include <algorithm>
#include <cmath>

namespace daimotion {
namespace lips {

namespace {

const double kSilent = 0.04;        /* loudness below this is a pause */
const double kLoudnessWeight = 8;   /* pauses must meet pauses */
const size_t kMostFrames = 12000;   /* two minutes; a line of speech is seconds */

double difference(const Frame &a, const Frame &b) {
    double sum = 0;
    for (int i = 0; i < kBands; ++i) sum += (a.band[i] - b.band[i]) * (a.band[i] - b.band[i]);
    return std::sqrt(sum / kBands) + kLoudnessWeight * std::fabs(a.loudness - b.loudness);
}

/* For every reference frame the recording frame it falls on. */
std::vector<size_t> warp(const std::vector<Frame> &ref, const std::vector<Frame> &rec) {
    const size_t n = ref.size(), m = rec.size();
    std::vector<float> cost(n * m, 1e30f);
    std::vector<unsigned char> from(n * m, 0);
    for (size_t i = 0; i < n; ++i)
        for (size_t j = 0; j < m; ++j) {
            const float here = static_cast<float>(difference(ref[i], rec[j]));
            float best = i || j ? 1e30f : 0;
            unsigned char way = 0;
            if (i && j && cost[(i - 1) * m + j - 1] < best) { best = cost[(i - 1) * m + j - 1]; way = 1; }
            if (i && cost[(i - 1) * m + j] < best) { best = cost[(i - 1) * m + j]; way = 2; }
            if (j && cost[i * m + j - 1] < best) { best = cost[i * m + j - 1]; way = 3; }
            cost[i * m + j] = best + here;
            from[i * m + j] = way;
        }
    std::vector<size_t> out(n, 0);
    for (size_t i = n - 1, j = m - 1;;) {
        out[i] = j;
        const unsigned char way = from[i * m + j];
        if (!way) break;
        if (way == 1 || way == 2) --i;
        if (way == 1 || way == 3) --j;
    }
    return out;
}

/* The span of frames that carry speech. */
std::pair<size_t, size_t> voiced(const std::vector<Frame> &f) {
    size_t first = 0, last = f.size();
    while (first < f.size() && f[first].loudness < kSilent) ++first;
    while (last > first + 1 && f[last - 1].loudness < kSilent) --last;
    return { first < last ? first : 0, last };
}

} // namespace

std::vector<Phone> align(const Sound &reference, const Sound &recording, std::vector<Phone> phones) {
    const std::vector<Frame> ref = features(reference), rec = features(recording);
    if (ref.empty() || rec.empty()) return phones;
    const std::pair<size_t, size_t> a = voiced(ref), b = voiced(rec);
    const std::vector<Frame> ref_speech(ref.begin() + a.first, ref.begin() + a.second);
    const std::vector<Frame> rec_speech(rec.begin() + b.first, rec.begin() + b.second);
    if (ref_speech.size() > kMostFrames || rec_speech.size() > kMostFrames) return phones;
    const std::vector<size_t> map = warp(ref_speech, rec_speech);
    const auto moved = [&](double seconds) {
        const double at = seconds / kHop - a.first;
        const size_t i = static_cast<size_t>(std::max(0.0, std::min(at, static_cast<double>(map.size() - 1))));
        return (b.first + map[i]) * kHop;
    };
    for (Phone &p : phones) {
        p.start = moved(p.start);
        p.end = std::max(p.start, moved(p.end));
    }
    return phones;
}

} // namespace lips
} // namespace daimotion
