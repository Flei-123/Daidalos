#include "voice_level.hpp"

#include <algorithm>
#include <cmath>

namespace daifilm {
namespace {

const double PI = 3.14159265358979;
const double LOWEST = 300, HIGHEST = 4000;      // Hz: rumble below is loud and hides no word

// What of a stereo sample lies in the band of speech.
class SpeechBand {
public:
    explicit SpeechBand(uint32_t rate) : low_(share_of(LOWEST, rate)), high_(share_of(HIGHEST, rate)) {}
    double pass(double left, double right) {
        kept_ += high_ * ((left + right) / 2 - kept_);
        rumble_ += low_ * (kept_ - rumble_);
        return kept_ - rumble_;
    }

private:
    static double share_of(double hz, uint32_t rate) { return 1 - std::exp(-2 * PI * hz / rate); }
    double low_, high_, kept_ = 0, rumble_ = 0;
};

double over_the_rest(const float *voices, const float *all, size_t frames, uint32_t rate) {
    SpeechBand voice(rate), rest(rate);
    double spoken = 0, beside = 0;
    for (size_t i = 0; i < frames * 2; i += 2) {
        const double v = voice.pass(voices[i], voices[i + 1]);
        const double r = rest.pass(all[i] - voices[i], all[i + 1] - voices[i + 1]);
        spoken += v * v;
        beside += r * r;
    }
    return spoken > 0 && beside > 0 ? std::min(10 * std::log10(spoken / beside), ALONE) : ALONE;
}

}  // namespace

std::vector<double> stand_out(const Film &film, const std::vector<float> &voices, const std::vector<float> &all,
                              uint32_t rate) {
    const size_t length = std::min(voices.size(), all.size()) / 2;
    std::vector<double> out;
    for (const Speech &line : film.speeches) {
        const size_t first = std::min(length, (size_t)(std::max(0.0, line.start) * rate));
        const size_t last = std::min(length, first + (size_t)(std::max(0.0, line.seconds) * rate));
        out.push_back(line.voice.empty() ? ALONE
                                         : over_the_rest(&voices[first * 2], &all[first * 2], last - first, rate));
    }
    return out;
}

}  // namespace daifilm
