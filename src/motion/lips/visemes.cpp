// Speech sounds to mouth shapes, smoothed the way lips really move.
#include "features.hpp"

#include <algorithm>
#include <cmath>

namespace daimotion {
namespace lips {

const char *const kShapeNames[kShapes] = { "viseme_sil", "viseme_PP", "viseme_FF", "viseme_TH", "viseme_DD",
                                           "viseme_kk",  "viseme_CH", "viseme_SS", "viseme_nn", "viseme_RR",
                                           "viseme_aa",  "viseme_E",  "viseme_I",  "viseme_O",  "viseme_U" };

namespace {

enum Shape { SIL, PP, FF, TH, DD, KK, CH, SS, NN, RR, AA, E, I, O, U };

/* SAMPA as Aulos writes it; diphthongs name the shape they start and end in. */
struct Row { const char *sampa; Shape first, second; };
const Row kRows[] = {
    { "_", SIL, SIL }, { "?", SIL, SIL }, { "p", PP, PP },  { "b", PP, PP },   { "m", PP, PP },
    { "f", FF, FF },   { "v", FF, FF },   { "w", U, U },    { "T", TH, TH },   { "D", TH, TH },
    { "t", DD, DD },   { "d", DD, DD },   { "l", NN, NN },  { "n", NN, NN },   { "N", KK, KK },
    { "k", KK, KK },   { "g", KK, KK },   { "x", KK, KK },  { "h", E, E },     { "s", SS, SS },
    { "z", SS, SS },   { "S", CH, CH },   { "Z", CH, CH },  { "C", CH, CH },   { "R", RR, RR },
    { "r", RR, RR },   { "j", I, I },     { "a", AA, AA },  { "a:", AA, AA },  { "A", AA, AA },
    { "V", AA, AA },   { "6", AA, AA },   { "{", E, E },    { "E", E, E },     { "E:", E, E },
    { "e:", E, E },    { "3:", E, E },    { "@", E, E },    { "I", I, I },     { "i:", I, I },
    { "O", O, O },     { "o:", O, O },    { "9", O, O },    { "2:", O, O },    { "U", U, U },
    { "u:", U, U },    { "Y", U, U },     { "y:", U, U },   { "aI", AA, I },   { "aU", AA, U },
    { "OY", O, I },    { "eI", E, I },    { "oU", O, U },
};

/* How far the jaw drops in each shape. */
const float kJaw[kShapes] = { 0, 0, 0.1f, 0.2f, 0.2f, 0.25f, 0.2f, 0.1f, 0.2f, 0.25f, 0.8f, 0.5f, 0.25f, 0.55f, 0.25f };

const double kSpread = 0.045;   /* seconds a mouth needs to get into a shape */
const double kQuiet = 0.03;

Row row_of(const std::string &sampa) {
    for (const Row &r : kRows)
        if (sampa == r.sampa) return r;
    return { "", SIL, SIL };
}

/* One shape per feature frame, silence wherever the recording is silent. */
std::vector<Shape> raw_shapes(const std::vector<Frame> &sound, const std::vector<Phone> &phones) {
    std::vector<Shape> out(sound.size(), SIL);
    for (const Phone &p : phones) {
        const Row r = row_of(p.sampa);
        const size_t a = static_cast<size_t>(p.start / kHop), b = static_cast<size_t>(p.end / kHop);
        for (size_t i = a; i <= b && i < out.size(); ++i) out[i] = i < (a + b + 1) / 2 ? r.first : r.second;
    }
    for (size_t i = 0; i < out.size(); ++i)
        if (sound[i].loudness < kQuiet && out[i] != PP) out[i] = SIL;
    return out;
}

} // namespace

Track track_of(const Sound &recording, const std::vector<Phone> &phones) {
    const std::vector<Frame> sound = features(recording);
    const std::vector<Shape> raw = raw_shapes(sound, phones);
    Track out;
    const size_t count = static_cast<size_t>(recording.samples.size() * kLipFps / recording.rate) + 1;
    for (size_t f = 0; f < count; ++f) {
        std::array<float, kShapes> w{};
        double total = 0, loud = 0;
        const double centre = f / kLipFps / kHop, reach = kSpread / kHop;
        for (int i = static_cast<int>(centre - reach); i <= static_cast<int>(centre + reach); ++i) {
            if (i < 0 || i >= static_cast<int>(raw.size())) continue;
            const double pull = 1 - std::fabs(i - centre) / (reach + 1);
            w[raw[i]] += static_cast<float>(pull);
            loud += pull * sound[i].loudness;
            total += pull;
        }
        if (total <= 0) { w[SIL] = 1; total = 1; }
        float jaw = 0;
        for (int s = 0; s < kShapes; ++s) {
            w[s] = static_cast<float>(w[s] / total);
            jaw += w[s] * kJaw[s];
        }
        /* A loud syllable opens wider than a murmured one. */
        out.jaw.push_back(std::min(1.0f, jaw * static_cast<float>(0.7 + 0.6 * loud / total)));
        out.shapes.push_back(w);
    }
    return out;
}

std::vector<Phone> guess_phones(const Sound &recording) {
    const std::vector<Frame> sound = features(recording);
    std::vector<Phone> out;
    for (size_t i = 0; i < sound.size(); ++i) {
        const Frame &f = sound[i];
        const char *sampa = f.loudness < kQuiet ? "_" : f.hiss > 0.5f ? "s" : f.loudness > 0.4f ? "a" : f.loudness > 0.15f ? "E" : "n";
        if (!out.empty() && out.back().sampa == sampa) out.back().end = (i + 1) * kHop;
        else out.push_back({ i * kHop, (i + 1) * kHop, sampa });
    }
    return out;
}

} // namespace lips
} // namespace daimotion
