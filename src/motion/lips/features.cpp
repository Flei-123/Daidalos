#include "features.hpp"

#include <algorithm>
#include <cmath>
#include <complex>

namespace daimotion {
namespace lips {

namespace {

const double kPi = 3.14159265358979323846;
const double kLowest = 80, kHighest = 7600, kHissFrom = 3000;   /* Hz */

void fft(std::vector<std::complex<double>> &a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const std::complex<double> step = std::polar(1.0, -2 * kPi / len);
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w = 1;
            for (size_t k = 0; k < len / 2; ++k, w *= step) {
                const std::complex<double> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
        }
    }
}

double mel(double hz) { return 2595 * std::log10(1 + hz / 700); }

Frame frame_at(const Sound &s, size_t start, size_t length, size_t size) {
    std::vector<std::complex<double>> spectrum(size);
    for (size_t i = 0; i < length && start + i < s.samples.size(); ++i)
        spectrum[i] = s.samples[start + i] * (0.54 - 0.46 * std::cos(2 * kPi * i / (length - 1)));
    fft(spectrum);
    Frame out;
    std::array<double, kBands> energy{};
    double total = 0, high = 0;
    const double low = mel(kLowest), span = mel(std::min(kHighest, s.rate / 2.0)) - low;
    for (size_t k = 1; k < size / 2; ++k) {
        const double hz = static_cast<double>(k) * s.rate / size, power = std::norm(spectrum[k]);
        const double at = (mel(hz) - low) / span * kBands;
        if (at >= 0 && at < kBands) energy[static_cast<int>(at)] += power;
        total += power;
        if (hz > kHissFrom) high += power;
    }
    for (int b = 0; b < kBands; ++b) out.band[b] = static_cast<float>(std::log(energy[b] + 1e-8));
    out.loudness = static_cast<float>(std::sqrt(total));
    out.hiss = static_cast<float>(total > 0 ? high / total : 0);
    return out;
}

} // namespace

std::vector<Frame> features(const Sound &sound) {
    const size_t length = static_cast<size_t>(kWindow * sound.rate), hop = static_cast<size_t>(kHop * sound.rate);
    size_t size = 1;
    while (size < length) size <<= 1;
    std::vector<Frame> out;
    for (size_t at = 0; at < sound.samples.size() && hop; at += hop) out.push_back(frame_at(sound, at, length, size));
    float loudest = 1e-9f;
    std::array<float, kBands> mean{};
    for (const Frame &f : out) {
        loudest = std::max(loudest, f.loudness);
        for (int b = 0; b < kBands; ++b) mean[b] += f.band[b] / out.size();
    }
    /* Without the mean a different voice and microphone still look alike. */
    for (Frame &f : out) {
        f.loudness /= loudest;
        for (int b = 0; b < kBands; ++b) f.band[b] -= mean[b];
    }
    return out;
}

} // namespace lips
} // namespace daimotion
