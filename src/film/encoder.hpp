// Pictures into a video file: piped straight into ffmpeg (h264, yuv420p,
// BT.709, faststart), or without ffmpeg as PNG files beside the WAV.
#ifndef DAI_FILM_ENCODER_HPP
#define DAI_FILM_ENCODER_HPP

#include "pixels.hpp"
#include "temp_file.hpp"

#include <cstdio>
#include <string>

namespace daifilm {

struct VideoFormat {
    int width, height, fps;
    double seconds;
};

class Encoder {
public:
    Encoder() = default;
    Encoder(const Encoder &) = delete;
    Encoder &operator=(const Encoder &) = delete;
    ~Encoder();

    // `out` ends in .mp4 (needs ffmpeg) or names a folder for single pictures.
    // `wav` may be "" for a silent film.
    bool open(const std::string &out, const VideoFormat &format, const std::string &wav, std::string *error);
    bool add(const Picture &picture, std::string *error);
    bool close(std::string *error);

private:
    std::string failure() const;

    FILE *pipe_ = nullptr;
    std::string folder_;
    VideoFormat format_{};
    int written_ = 0;
    TempFile log_{ "ffmpeg.log" };
};

// The ffmpeg to use: $DAI_FFMPEG or "ffmpeg" on the path; "" when neither runs.
std::string find_ffmpeg();

}  // namespace daifilm

#endif
