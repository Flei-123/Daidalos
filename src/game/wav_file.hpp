#ifndef DAI_GAME_WAV_FILE_HPP
#define DAI_GAME_WAV_FILE_HPP

#include <cstdint>
#include <vector>

namespace daigame {

// Interleaved stereo floats as a 16 bit PCM WAV. Returns the peak level
// (0..1+), or a negative value when the file cannot be written.
double write_wav(const char *path, const std::vector<float> &mix, uint32_t rate);

}  // namespace daigame

#endif
