// A text read aloud by Aulos: which speech sounds it has, in which order and how long.
#ifndef DAI_MOTION_LIPS_READ_ALOUD_HPP
#define DAI_MOTION_LIPS_READ_ALOUD_HPP

#include "lips.hpp"

namespace daimotion {
namespace lips {

/* `lang` is de or en. */
bool read_aloud(const std::string &text, const std::string &lang, Sound *out, std::vector<Phone> *phones,
                std::string *err);

/* The mouth of a recording: its times come from the text, or are guessed where that is empty. */
bool lips_of(const Sound &recording, const std::string &text, const std::string &lang, std::vector<Phone> *phones,
             Track *out, std::string *err);

} // namespace lips
} // namespace daimotion

#endif
