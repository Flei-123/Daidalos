// Mouth shapes over time from a recording of speech.
#ifndef DAI_MOTION_LIPS_HPP
#define DAI_MOTION_LIPS_HPP

#include <array>
#include <string>
#include <vector>

namespace daimotion {
namespace lips {

const int    kShapes = 15;
const double kLipFps = 30;
/* "viseme_sil" ... "viseme_U": the channel names of the contract, in order. */
extern const char *const kShapeNames[kShapes];

struct Sound {
    std::vector<float> samples;   /* mono, -1..1 */
    int                rate = 0;
};

bool read_wav(const std::string &path, Sound &out, std::string *err);

/* A speech sound with its time, SAMPA as Aulos writes it. */
struct Phone {
    double      start = 0, end = 0;
    std::string sampa;
};

struct Track {
    std::vector<std::array<float, kShapes>> shapes;   /* weights sum to 1 */
    std::vector<float>                      jaw;      /* jawOpen 0..1 */
};

/* Moves the times of `phones`, spoken in `reference`, to where the same sounds
 * are in `recording`. */
std::vector<Phone> align(const Sound &reference, const Sound &recording, std::vector<Phone> phones);

/* A track out of timed phones; `recording` gives length and loudness. */
Track track_of(const Sound &recording, const std::vector<Phone> &phones);

/* Without a text: open and narrow mouths guessed from loudness and hiss. */
std::vector<Phone> guess_phones(const Sound &recording);

} // namespace lips
} // namespace daimotion

#endif
