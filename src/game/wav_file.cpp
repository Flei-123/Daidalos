#include "wav_file.hpp"

#include <cstdio>

namespace daigame {

double write_wav(const char *path, const std::vector<float> &mix, uint32_t rate) {
    FILE *file = std::fopen(path, "wb");
    if (!file) return -1.0;
    const uint16_t channels = 2, bits = 16, format_pcm = 1;
    const uint16_t block_align = (uint16_t)(channels * bits / 8);
    const uint32_t byte_rate = rate * block_align;
    const uint32_t data_bytes = (uint32_t)mix.size() * 2;
    const uint32_t riff_size = 36 + data_bytes;
    const uint32_t fmt_size = 16;
    std::fwrite("RIFF", 1, 4, file);
    std::fwrite(&riff_size, 4, 1, file);
    std::fwrite("WAVEfmt ", 1, 8, file);
    std::fwrite(&fmt_size, 4, 1, file);
    std::fwrite(&format_pcm, 2, 1, file);
    std::fwrite(&channels, 2, 1, file);
    std::fwrite(&rate, 4, 1, file);
    std::fwrite(&byte_rate, 4, 1, file);
    std::fwrite(&block_align, 2, 1, file);
    std::fwrite(&bits, 2, 1, file);
    std::fwrite("data", 1, 4, file);
    std::fwrite(&data_bytes, 4, 1, file);
    double peak = 0;
    for (float v : mix) {
        const double level = v < 0 ? -v : v;
        if (level > peak) peak = level;
        const float clamped = v > 1.0f ? 1.0f : (v < -1.0f ? -1.0f : v);
        const int16_t sample = (int16_t)(clamped * 32767.0f);
        std::fwrite(&sample, 2, 1, file);
    }
    std::fclose(file);
    return peak;
}

}  // namespace daigame
